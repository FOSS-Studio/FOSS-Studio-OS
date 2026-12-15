// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "core.h"
#include "memfd_alloc.h"
#include "server.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

struct TSink : ActionSink {
    int cnt[8];
    Msg last_apply;
    uint64_t bufh[3];
    void reset() { memset(cnt, 0, sizeof cnt); memset(&last_apply, 0, sizeof last_apply); memset(bufh, 0, sizeof bufh); }
    void on_action(const Action& a) override {
        cnt[int(a.kind)]++;
        if (a.kind == ActionKind::Apply) last_apply = a.msg;
        if (a.kind == ActionKind::Send && a.msg.type == kMsgWindowBuffers)
            for (int i = 0; i < 3; i++) bufh[i] = a.handles[i];
    }
};

static const CoreConfig CFG = {1080, 2400, 60000};
static MemfdAllocator MA;
static Core CORE(CFG, &MA);
static TSink SINK;
static Server SRV(CORE, &SINK);
static uint32_t g_uid = 10000;
static bool uid_tbl(int, void*, uint32_t* u) { *u = g_uid; return true; }

static uint64_t rs = 0x2545F4914F6CDD1Dull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static int nfd() {
    DIR* d = opendir("/proc/self/fd");
    int n = 0;
    while (d && readdir(d)) n++;
    if (d) closedir(d);
    return n;
}

static Msg mk(uint32_t t, std::initializer_list<int64_t> v) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = t;
    size_t i = 0;
    for (int64_t x : v) m.v[i++] = x;
    return m;
}

static void pump() {
    for (int i = 0; i < 50; i++)
        if (SRV.poll(0) == 0) break;
}

static int connect_client(uint32_t uid, int* id) {
    g_uid = uid;
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) != 0) { perror("socketpair"); exit(1); }
    *id = SRV.add_client(sv[0]);
    return sv[1];
}

static bool send_raw(int fd, const uint8_t* b, size_t n, int nf = 0, const int* fds = nullptr) {
    struct iovec iov;
    iov.iov_base = const_cast<uint8_t*>(b);
    iov.iov_len = n;
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(8 * sizeof(int))];
    if (nf) {
        memset(ctl, 0, sizeof ctl);
        mh.msg_control = ctl;
        mh.msg_controllen = CMSG_SPACE(nf * sizeof(int));
        struct cmsghdr* cm = CMSG_FIRSTHDR(&mh);
        cm->cmsg_level = SOL_SOCKET;
        cm->cmsg_type = SCM_RIGHTS;
        cm->cmsg_len = CMSG_LEN(nf * sizeof(int));
        memcpy(CMSG_DATA(cm), fds, nf * sizeof(int));
    }
    return sendmsg(fd, &mh, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(n);
}

static bool send_msg(int fd, const Msg& m, int nf = 0, const int* fds = nullptr) {
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (!msg_encode(m, Dir::ToServer, b, sizeof b, &n)) return false;
    return send_raw(fd, b, n, nf, fds);
}

// 1 = mensagem, 0 = nada, -1 = fim da conexao, -2 = invalida
static int recv_msg(int fd, Msg* m, int fds[3], int* nfds) {
    uint8_t buf[512];
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(4 * sizeof(int))];
    struct iovec iov;
    iov.iov_base = buf;
    iov.iov_len = sizeof buf;
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = ctl;
    mh.msg_controllen = sizeof ctl;
    *nfds = 0;
    const ssize_t r = recvmsg(fd, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
    if (r < 0) return errno == EAGAIN ? 0 : -1;
    for (struct cmsghdr* cm = CMSG_FIRSTHDR(&mh); cm; cm = CMSG_NXTHDR(&mh, cm)) {
        if (cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS) continue;
        const size_t cnt = (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        for (size_t i = 0; i < cnt && *nfds < 3; i++) memcpy(&fds[(*nfds)++], CMSG_DATA(cm) + i * sizeof(int), sizeof(int));
    }
    if (r == 0) return -1;
    return msg_decode(buf, size_t(r), uint32_t(*nfds), Dir::ToClient, m) == DecodeError::Ok ? 1 : -2;
}

static bool expect(int fd, uint32_t type, Msg* out = nullptr, int fds[3] = nullptr, int* nf = nullptr) {
    Msg m;
    int f[3], n = 0;
    const int r = recv_msg(fd, &m, f, &n);
    if (r != 1 || m.type != type) return false;
    if (out) *out = m;
    if (fds) for (int i = 0; i < n; i++) fds[i] = f[i];
    else for (int i = 0; i < n; i++) close(f[i]);
    if (nf) *nf = n;
    return true;
}
static bool expect_eof(int fd) { Msg m; int f[3], n; return recv_msg(fd, &m, f, &n) == -1; }
static bool expect_error_then_eof(int fd, uint32_t code) {
    Msg m;
    return expect(fd, kMsgError, &m) && m.v[0] == int64_t(code) && expect_eof(fd);
}

static int hello(uint32_t uid, int* id) {
    const int c = connect_client(uid, id);
    send_msg(c, mk(kMsgHello, {2, 0}));
    pump();
    return c;
}

static uint32_t make_window(int c, int64_t w, int64_t h, int fds[3] = nullptr) {
    send_msg(c, mk(kMsgCreateWindow, {w, h, 0}));
    pump();
    Msg m;
    int nf = 0;
    if (!expect(c, kMsgWindowBuffers, &m, fds, &nf) || nf != 3) return 0;
    return uint32_t(m.v[0]);
}

int main() {
    SINK.reset();
    SRV.set_uid_fn(uid_tbl, nullptr);
    const int fd0 = nfd();

    // ---- handshake e buffers ----
    int id = -1;
    int a = hello(10000, &id);
    {
        Msg m;
        check("conectou", id >= int(kSystemSlots) && SRV.client_count() == 1);
        check("welcome", expect(a, kMsgWelcome, &m) && m.v[0] == 2 && m.v[2] == 1080 && m.v[5] == 300);
        int fds[3] = {-1, -1, -1};
        const uint32_t w = make_window(a, 100, 200, fds);
        check("janela-com-3-fds", w == 1 && fds[0] >= 0 && fds[1] >= 0 && fds[2] >= 0);
        struct stat st;
        check("tamanho-do-memfd", fstat(fds[0], &st) == 0 && st.st_size == 448 * 200);
        check("selos-7", (fcntl(fds[0], 1034 /* F_GET_SEALS */) & 7) == 7);  // o 0x20 (EXEC) vem do kernel 6.3 em diante
        errno = 0;
        check("nao-encolhe", ftruncate(fds[0], 10) != 0 && errno == EPERM);
        errno = 0;
        check("nao-cresce", ftruncate(fds[0], 448 * 400) != 0 && errno == EPERM);
        uint8_t* cm = (uint8_t*)mmap(nullptr, 448 * 200, PROT_READ | PROT_WRITE, MAP_SHARED, fds[0], 0);
        check("cliente-mapeia-escrita", cm != MAP_FAILED);
        if (cm != MAP_FAILED) {
            cm[0] = 0x5A;
            cm[448 * 200 - 1] = 0xA5;
            uint8_t* sm = (uint8_t*)mmap(nullptr, 448 * 200, PROT_READ, MAP_SHARED,
                                         MemfdAllocator::fd_of(SINK.bufh[0]), 0);
            check("memoria-compartilhada-com-o-dds", sm != MAP_FAILED && sm[0] == 0x5A && sm[448 * 200 - 1] == 0xA5);
            if (sm != MAP_FAILED) munmap(sm, 448 * 200);
            munmap(cm, 448 * 200);
        }
        check("handles-distintos-dos-fds", SINK.bufh[0] && SINK.bufh[1] && SINK.bufh[2]);
        for (int i = 0; i < 3; i++) close(fds[i]);

        // commit, mailbox e fence
        send_msg(a, mk(kMsgCommit, {w, 0, 0, 0, 0, 10, 10, 0}));
        pump();
        check("commit-aplicado", SINK.cnt[int(ActionKind::Apply)] == 1 && SINK.last_apply.type == kMsgCommit);
        check("commit-sem-resposta", !expect(a, kMsgBufferReleased));
        send_msg(a, mk(kMsgCommit, {w, 0, 1, 0, 0, 10, 10, 0}));
        pump();
        Msg r;
        check("mailbox-devolve", expect(a, kMsgBufferReleased, &r) && r.v[0] == w && r.v[2] == 0);
        const int ev = eventfd(0, EFD_CLOEXEC);
        send_msg(a, mk(kMsgCommit, {w, 0, 2, 0, 0, 10, 10, 1}), 1, &ev);
        close(ev);
        pump();
        check("commit-com-fence", SINK.cnt[int(ActionKind::Apply)] == 3 && expect(a, kMsgBufferReleased));
        check("sem-fence-aceita-fd", [&] {
            const int e2 = eventfd(0, EFD_CLOEXEC);
            send_msg(a, mk(kMsgMove, {w, 1, 1}), 0);
            uint8_t b[kMsgMaxSize];
            size_t n = 0;
            msg_encode(mk(kMsgMove, {w, 1, 1}), Dir::ToServer, b, sizeof b, &n);
            send_raw(a, b, n, 1, &e2);
            close(e2);
            pump();
            return expect_error_then_eof(a, kErrFds);
        }());
        check("cliente-removido-do-nucleo", CORE.conn_count() == 0 && SRV.client_count() == 0 &&
                                                SINK.cnt[int(ActionKind::WindowDestroyed)] == 1);
        check("memoria-liberada", MA.live() == 0 && CORE.live_handles() == 0);
        close(a);
    }

    // ---- violacoes de protocolo ----
    {
        uint8_t five[5] = {1, 2, 3, 4, 5};
        a = connect_client(10000, &id);
        send_raw(a, five, 5);
        pump();
        check("5-bytes", expect_error_then_eof(a, kErrInvalid) && SRV.client_count() == 0);
        close(a);

        a = connect_client(10000, &id);
        uint8_t unk[8] = {77, 0, 0, 0, 8, 0, 0, 0};
        send_raw(a, unk, 8);
        pump();
        check("tipo-desconhecido", expect_error_then_eof(a, kErrInvalid));
        close(a);

        a = connect_client(10000, &id);
        uint8_t big[300];
        memset(big, 0, sizeof big);
        big[0] = 1; big[4] = 0x2C; big[5] = 0x01;
        send_raw(a, big, 300);
        pump();
        check("datagrama-grande", expect_error_then_eof(a, kErrSize));
        close(a);

        a = connect_client(10000, &id);
        int e5[5];
        for (int i = 0; i < 5; i++) e5[i] = eventfd(0, EFD_CLOEXEC);
        uint8_t hb[16];
        size_t hn = 0;
        msg_encode(mk(kMsgHello, {2, 0}), Dir::ToServer, hb, sizeof hb, &hn);
        send_raw(a, hb, hn, 5, e5);
        for (int i = 0; i < 5; i++) close(e5[i]);
        pump();
        check("5-fds", expect_error_then_eof(a, kErrFds));
        close(a);

        a = connect_client(10000, &id);
        const int e1 = eventfd(0, EFD_CLOEXEC);
        send_raw(a, hb, hn, 1, &e1);
        close(e1);
        pump();
        check("hello-com-fd", expect_error_then_eof(a, kErrFds));
        close(a);

        a = connect_client(10000, &id);
        send_msg(a, mk(kMsgMove, {1, 0, 0}));
        pump();
        check("mensagem-antes-do-hello", expect_error_then_eof(a, kErrState));
        close(a);

        a = connect_client(10000, &id);
        send_raw(a, nullptr, 0);
        pump();
        check("datagrama-vazio", expect_eof(a) && SRV.client_count() == 0);
        close(a);
        check("nada-sobrou", CORE.conn_count() == 0 && nfd() == fd0);
    }

    // ---- limite por uid e desconexao ----
    {
        a = hello(10000, &id);
        int id2 = 0;
        const int b = connect_client(10000, &id2);
        pump();
        check("segunda-conexao-do-uid-recusada", id2 == -1 && expect_eof(b) && SRV.client_count() == 1);
        close(b);
        const uint32_t w = (expect(a, kMsgWelcome), make_window(a, 64, 64));
        check("janela-antes-de-cair", w != 0 && MA.live() == 3);
        close(a);
        pump();
        check("cliente-fechou", SRV.client_count() == 0 && MA.live() == 0 && CORE.live_handles() == 0);
    }

    // ---- cliente lento ----
    {
        int ida = 0, idb = 0;
        const int ca = hello(10000, &ida), cb = hello(10001, &idb);
        expect(ca, kMsgWelcome);
        expect(cb, kMsgWelcome);
        const uint32_t wb = make_window(cb, 100, 100);
        check("lento-pronto", wb != 0 && SRV.client_count() == 2);
        int i = 0;
        for (; i < 20000 && SRV.client_count() == 2; i++) {
            CORE.on_frame(wb, uint32_t(i), 0, monotonic_ns());
            SRV.run_actions();
        }
        check("lento-desconectado", SRV.client_count() == 1 && SRV.slow_drops() >= 1);
        check("lento-nao-afeta-o-outro", make_window(ca, 50, 50) != 0 && CORE.check_invariants());
        close(cb);
        close(ca);
        pump();
        check("lento-limpo", SRV.client_count() == 0 && MA.live() == 0 && CORE.live_handles() == 0);
    }

    // ---- socket de escuta com SO_PEERCRED ----
    {
        // TMPDIR: o /tmp do Termux nao e gravavel.
        const char* tmp = getenv("TMPDIR");
        char dir[96];
        snprintf(dir, sizeof dir, "%s/ddssrvXXXXXX", tmp && *tmp ? tmp : "/tmp");
        if (!mkdtemp(dir)) { printf("mkdtemp falhou em %s (defina TMPDIR para uma pasta gravavel)\n", dir); return 1; }
        char path[128];
        snprintf(path, sizeof path, "%s/dds.sock", dir);
        SRV.set_uid_fn(peercred_uid, nullptr);
        check("escuta", SRV.listen_on(path));
        struct stat st;
        check("modo-0666", stat(path, &st) == 0 && (st.st_mode & 0777) == 0666);
        const int c = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        struct sockaddr_un sa;
        memset(&sa, 0, sizeof sa);
        sa.sun_family = AF_UNIX;
        memcpy(sa.sun_path, path, strlen(path));
        check("cliente-conecta", connect(c, (struct sockaddr*)&sa, sizeof sa) == 0);
        pump();
        check("aceitou", SRV.client_count() == 1);
        send_msg(c, mk(kMsgHello, {2, 0}));
        pump();
        Msg m;
        const uint32_t band = getuid() < kSystemUidLimit ? 500 : 300;
        check("uid-pelo-kernel", expect(c, kMsgWelcome, &m) && uint32_t(m.v[5]) == band);
        close(c);
        pump();
        SRV.close_listener();
        check("socket-removido", stat(path, &st) != 0);
        rmdir(dir);
        SRV.set_uid_fn(uid_tbl, nullptr);
        check("escuta-limpa", SRV.client_count() == 0 && MA.live() == 0);
    }

    // ---- trafego valido em volume ----
    {
        size_t vsent = 0;
        bool stayed = true;
        for (int it = 0; it < 300; it++) {
            int cid = 0;
            const int c = connect_client(10000 + uint32_t(it % 3), &cid);
            if (cid < 0) { close(c); stayed = false; break; }
            send_msg(c, mk(kMsgHello, {2, 0}));
            pump();
            expect(c, kMsgWelcome);
            int fds[3] = {-1, -1, -1};
            const uint32_t w = make_window(c, 50 + int64_t(rnd() % 100), 50 + int64_t(rnd() % 100), fds);
            for (int i = 0; i < 3; i++) if (fds[i] >= 0) close(fds[i]);
            if (w == 0) { stayed = false; close(c); pump(); break; }
            const int n = 20 + int(rnd() % 40);
            for (int k = 0; k < n; k++) {
                Msg m;
                switch (rnd() % 5) {
                case 0: m = mk(kMsgMove, {w, int64_t(rnd() % 200) - 100, int64_t(rnd() % 200) - 100}); break;
                case 1: m = mk(kMsgSetOpacity, {w, int64_t(rnd() % 256)}); break;
                case 2: m = mk(kMsgAnimate, {w, 1, 10, 10, 100, 0}); break;
                case 3: m = mk(kMsgRequestFrame, {w}); break;
                default: m = mk(kMsgTxnBegin, {}); send_msg(c, m); m = mk(kMsgMove, {w, 1, 2}); send_msg(c, m); m = mk(kMsgTxnEnd, {}); vsent += 2; break;
                }
                if (!send_msg(c, m)) { stayed = false; break; }
                vsent++;
                if (k % 8 == 0) pump();
            }
            pump();
            if (SRV.client_count() != 1) stayed = false;
            close(c);
            pump();
            if (SRV.client_count() != 0 || !CORE.check_invariants()) stayed = false;
        }
        printf("   trafego valido: %zu mensagens\n", vsent);
        check("trafego-valido-nao-derruba-ninguem", stayed && vsent > 5000);
        check("trafego-valido-sem-vazamento", MA.live() == 0 && CORE.live_handles() == 0 && nfd() == fd0);
    }

    // ---- fuzzer pelo socket ----
    {
        size_t sent = 0, answered = 0;
        for (int it = 0; it < 400; it++) {
            int cid = 0;
            const int c = connect_client(10000 + uint32_t(it % 3), &cid);
            if (cid < 0) { close(c); continue; }
            if (rnd() % 10 < 7) send_msg(c, mk(kMsgHello, {2, 0}));
            const int n = 1 + int(rnd() % 30);
            for (int k = 0; k < n; k++) {
                uint8_t b[300];
                size_t len = rnd() % 301;
                const uint64_t kind = rnd() % 4;
                if (kind < 2) {  // mensagem valida (campos pequenos)
                    const MsgSpec* sp;
                    do { sp = msg_spec_at(rnd() % msg_spec_count()); } while (sp->dir != Dir::ToServer);
                    Msg m;
                    memset(&m, 0, sizeof m);
                    m.type = sp->type;
                    for (uint32_t f = 0; f < sp->nfields; f++) {
                        const uint64_t span = uint64_t(sp->f[f].max - sp->f[f].min) + 1;
                        m.v[f] = sp->f[f].min + int64_t(rnd() % (span < 40 ? span : 40));
                    }
                    if (sp->nfields && sp->f[0].min == 1 && sp->f[0].max == 0xFFFFFFFFLL) m.v[0] = 1 + int64_t(rnd() % 4);
                    if (m.type == kMsgCreateWindow) { m.v[0] = 50 + int64_t(rnd() % 100); m.v[1] = 50 + int64_t(rnd() % 100); }
                    if (m.type == kMsgResize) { m.v[1] = 50 + int64_t(rnd() % 100); m.v[2] = 50 + int64_t(rnd() % 100); }
                    if (m.type == kMsgAnimate) { m.v[kAnimProp] = 1; m.v[kAnimX] = 5; m.v[kAnimY] = 5; }
                    if (msg_encode(m, Dir::ToServer, b, sizeof b, &len)) {
                    } else len = 0;
                } else {
                    for (size_t i = 0; i < len; i++) b[i] = uint8_t(rnd());
                    if (kind == 2 && len >= 8) {
                        const MsgSpec* sp = msg_spec_at(rnd() % msg_spec_count());
                        b[0] = uint8_t(sp->type); b[1] = b[2] = b[3] = 0;
                        b[4] = uint8_t(len); b[5] = b[6] = b[7] = 0;
                    }
                }
                int efd[2], nf = rnd() % 4 == 0 ? 1 + int(rnd() % 2) : 0;
                for (int i = 0; i < nf; i++) efd[i] = eventfd(0, EFD_CLOEXEC);
                if (!send_raw(c, b, len, nf, efd)) { for (int i = 0; i < nf; i++) close(efd[i]); break; }
                for (int i = 0; i < nf; i++) close(efd[i]);
                sent++;
                if (k % 5 == 0) pump();
            }
            pump();
            Msg m;
            int f[3], nn;
            while (recv_msg(c, &m, f, &nn) > 0) {
                answered++;
                for (int i = 0; i < nn; i++) close(f[i]);
            }
            close(c);
            pump();
            if (CORE.conn_count() != SRV.client_count() || !CORE.check_invariants()) break;
        }
        printf("   fuzzer: %zu datagramas, %zu respostas\n", sent, answered);
        pump();
        check("fuzzer-invariantes", CORE.check_invariants() && !CORE.overflowed() && SRV.client_count() == 0 &&
                                        CORE.conn_count() == 0);
        check("fuzzer-sem-vazamento", MA.live() == 0 && CORE.live_handles() == 0 && nfd() == fd0);
        check("fuzzer-alcancou-o-nucleo", sent > 300 && answered > 100);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
