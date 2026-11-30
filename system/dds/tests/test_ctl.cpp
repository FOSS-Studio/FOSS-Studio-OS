// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Fatia 3b: canal dds-ctl (tabela, transacao, uid), pendencia de REQUEST_FRAME,
// temporizador de FRAME e avisos ao appsd.
#include "core.h"
#include "ctl.h"
#include "memfd_alloc.h"
#include "msg.h"
#include "server.h"
#include "testalloc.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static Msg mk(uint32_t t, std::initializer_list<int64_t> v) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = t;
    size_t i = 0;
    for (int64_t x : v) m.v[i++] = x;
    return m;
}

static const uint64_t SEC = 1000000000ull;

// ---------------------------------------------------------------------------
// 1. Tabela do canal de controle
// ---------------------------------------------------------------------------

static void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}
static size_t raw(uint8_t* b, uint32_t type, std::initializer_list<uint32_t> f) {
    put32(b, type);
    put32(b + 4, uint32_t(8 + 4 * f.size()));
    size_t o = 8;
    for (uint32_t x : f) { put32(b + o, x); o += 4; }
    return o;
}

static void test_table() {
    check("ctl-numeros", kCtlBackground == 1 && kCtlForeground == 2 && kCtlBegin == 3 && kCtlEnd == 4 &&
                             kCtlUnresponsive == 101 && kCtlWindowGone == 102 && kCtlSnapshotReady == 103 &&
                             kCtlWindowNew == 104 && kCtlTxnMax == 16);
    check("ctl-tabela-8-e-app-19", msg_spec_count(Chan::Ctl) == 8 && msg_spec_count() == 19);

    bool rt = true;
    for (size_t i = 0; i < msg_spec_count(Chan::Ctl); i++) {
        const MsgSpec* s = msg_spec_at(Chan::Ctl, i);
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = s->type;
        for (uint32_t k = 0; k < s->nfields; k++) m.v[k] = 5;
        uint8_t b[kMsgMaxSize];
        size_t n = 0;
        Msg d;
        rt = rt && msg_encode(Chan::Ctl, m, s->dir, b, sizeof b, &n) &&
             msg_decode(Chan::Ctl, b, n, 0, s->dir, &d) == DecodeError::Ok && memcmp(&d, &m, sizeof m) == 0;
    }
    check("ctl-ida-e-volta", rt);

    uint8_t b[64];
    Msg m;
    size_t n = raw(b, kCtlBackground, {0});
    check("ctl-janela-0-recusada", msg_decode(Chan::Ctl, b, n, 0, Dir::ToServer, &m) == DecodeError::BadField);
    n = raw(b, kCtlWindowNew, {5, 20000});
    check("ctl-uid-fora-da-faixa", msg_decode(Chan::Ctl, b, n, 0, Dir::ToClient, &m) == DecodeError::BadField);
    n = raw(b, kCtlWindowNew, {5, 19999});
    check("ctl-uid-19999-ok", msg_decode(Chan::Ctl, b, n, 0, Dir::ToClient, &m) == DecodeError::Ok);
    n = raw(b, kCtlBackground, {5});
    check("ctl-nenhum-fd", msg_decode(Chan::Ctl, b, n, 1, Dir::ToServer, &m) == DecodeError::BadFds);
    check("ctl-direcao-errada", msg_decode(Chan::Ctl, b, n, 0, Dir::ToClient, &m) == DecodeError::UnknownType);
    n = raw(b, kCtlBegin, {});
    check("ctl-begin-sem-corpo", msg_decode(Chan::Ctl, b, n, 0, Dir::ToServer, &m) == DecodeError::Ok);
    n = raw(b, kCtlBegin, {1});
    check("ctl-begin-com-corpo-recusado", msg_decode(Chan::Ctl, b, n, 0, Dir::ToServer, &m) == DecodeError::BadLength);

    // canal errado: o mesmo numero, outro tamanho
    n = raw(b, kMsgHello, {2, 0});  // HELLO do canal dos apps
    check("hello-no-canal-ctl", msg_decode(Chan::Ctl, b, n, 0, Dir::ToServer, &m) == DecodeError::BadLength);
    n = raw(b, kCtlWindowNew, {5, 10000});  // WINDOW_NEW no canal dos apps (104 = FRAME)
    check("window-new-no-canal-app", msg_decode(Chan::App, b, n, 0, Dir::ToClient, &m) != DecodeError::Ok);
    n = raw(b, kCtlBegin, {});  // CTL_BEGIN no canal dos apps (3 = RESIZE)
    check("ctl-begin-no-canal-app", msg_decode(Chan::App, b, n, 0, Dir::ToServer, &m) != DecodeError::Ok);

    // fuzzer da tabela: o que decodifica tem de recodificar igual
    bool canon = true;
    size_t accepted = 0;
    for (int i = 0; i < 200000; i++) {
        uint8_t x[40];
        size_t len;
        const uint64_t mode = rnd() % 4;
        if (mode == 0) {
            len = rnd() % 40;
            for (size_t k = 0; k < len; k++) x[k] = uint8_t(rnd());
        } else {
            const uint32_t types[] = {1, 2, 3, 4, 101, 102, 103, 104, 5, 0};
            const uint32_t t = types[rnd() % 10];
            const size_t nf = t == kCtlWindowNew ? 2 : (t == kCtlBegin || t == kCtlEnd) ? 0 : 1;
            len = raw(x, t, {uint32_t(rnd() % 3 ? rnd() % 100 : rnd()), uint32_t(rnd() % 30000)});
            put32(x + 4, uint32_t(8 + 4 * nf));
            len = 8 + 4 * nf;
            if (mode == 3) x[rnd() % len] ^= uint8_t(1u << (rnd() % 8));
        }
        for (Dir d : {Dir::ToServer, Dir::ToClient}) {
            Msg o;
            if (msg_decode(Chan::Ctl, x, len, 0, d, &o) == DecodeError::Ok) {
                accepted++;
                uint8_t y[40];
                size_t yn = 0;
                canon = canon && msg_encode(Chan::Ctl, o, d, y, sizeof y, &yn) && yn == len && memcmp(x, y, len) == 0;
            }
        }
    }
    printf("   fuzzer da tabela: %zu aceitas\n", accepted);
    check("ctl-fuzzer-canonico", canon && accepted > 1000);
}

// ---------------------------------------------------------------------------
// 2. Nucleo: pendencia de REQUEST_FRAME, vsync e prazo; transacao de controle
// ---------------------------------------------------------------------------

static Core* C;
static TestAlloc AL;
static Action A[kMaxActions];
static size_t NA;
static uint64_t T;

static void drain() {
    NA = C->action_count();
    for (size_t i = 0; i < NA; i++) A[i] = C->action(i);
    C->clear_actions();
}
static size_t nk(ActionKind k) {
    size_t n = 0;
    for (size_t i = 0; i < NA; i++) n += A[i].kind == k;
    return n;
}
static size_t nsend(uint32_t type) {
    size_t n = 0;
    for (size_t i = 0; i < NA; i++) n += A[i].kind == ActionKind::Send && A[i].msg.type == type;
    return n;
}
static void snd(int c, const Msg& m) {
    C->on_message(c, m, T);
    drain();
}
static int active(uint32_t uid) {
    int c = -1;
    C->on_connect(uid, T, &c);
    snd(c, mk(kMsgHello, {2, 0}));
    return c;
}
static uint32_t mkwin(int c) {
    snd(c, mk(kMsgCreateWindow, {100, 200, 0}));
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == ActionKind::WindowCreated) return A[i].win;
    return 0;
}
static uint32_t shown_win(int c) {
    const uint32_t w = mkwin(c);
    snd(c, mk(kMsgCommit, {int64_t(w), 0, 0, 0, 0, 10, 10, 0}));
    C->on_present(w);
    drain();
    return w;
}
static bool good() { return C->check_invariants() && AL.live() == long(C->live_handles()) && AL.doubles() == 0; }
static void fresh() {
    delete C;
    AL.reset();
    C = new Core(CoreConfig{1080, 2400, 60000}, &AL);
    T = 0;
    NA = 0;
}

static void test_frames() {
    fresh();
    const int a = active(10000), b = active(10001);
    const uint32_t wa = mkwin(a), wb = mkwin(b);
    check("sem-pedido-sem-frame", !C->needs_tick() && C->on_vsync(1000, T) == 0);
    drain();
    check("sem-pedido-sem-acao", NA == 0);

    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    check("pedido-liga-o-tick", C->needs_tick());
    check("pedido-vai-ao-compositor", nk(ActionKind::Apply) == 1);
    const uint32_t n = C->on_vsync(5000, 10);
    drain();
    check("um-frame-so-para-quem-pediu", n == 1 && nsend(kMsgFrame) == 1 && NA == 1 && A[0].client == a &&
                                             A[0].msg.v[0] == wa && A[0].msg.v[1] == 1 && A[0].msg.v[2] == 5000 &&
                                             msg_check(A[0].msg, Dir::ToClient));
    check("pedido-vale-um-quadro", !C->needs_tick() && C->on_vsync(6000, 20) == 0);
    drain();

    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    check("dois-pedidos-um-frame", C->on_vsync(7000, 30) == 1);
    drain();
    check("seq-cresce", nsend(kMsgFrame) == 1 && A[0].msg.v[1] == 2);

    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    snd(b, mk(kMsgRequestFrame, {int64_t(wb)}));
    check("dois-donos-dois-frames", C->on_vsync(8000, 40) == 2);
    drain();
    check("seq-distintos", nsend(kMsgFrame) == 2 && A[0].msg.v[1] != A[1].msg.v[1] && good());

    // janela no fundo nao recebe FRAME
    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    check("bg-limpa-o-pedido", C->on_background(wa) && !C->needs_tick());
    drain();
    check("bg-sem-frame", C->on_vsync(9000, 50) == 0);
    drain();
    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    check("pedido-em-janela-recolhida-ignorado", !C->needs_tick() && C->on_vsync(9500, 55) == 0 && good());
    drain();

    // FOREGROUND nao herda pedido; FRAME nao liga prazo
    T = 100;
    check("fg", C->on_foreground(wa, T));
    drain();
    snd(a, mk(kMsgCommit, {int64_t(wa), 1, 0, 0, 0, 10, 10, 0}));
    C->on_present(wa);
    drain();
    check("fg-sem-pedido", !C->needs_tick());
    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    C->on_vsync(10000, 60);
    drain();
    C->on_tick(100 * SEC);
    drain();
    check("frame-nao-liga-prazo", NA == 0 && C->state(a) == CState::Active && !C->needs_tick());

    // dono em fechamento nao recebe FRAME
    snd(b, mk(kMsgRequestFrame, {int64_t(wb)}));
    snd(b, mk(kMsgTxnEnd, {}));  // fora de transacao: derruba b
    check("dono-fechando", C->state(b) == CState::Closing);
    check("fechando-sem-frame", C->on_vsync(11000, 70) == 0 && good());
    drain();

    // janela destruida limpa o pedido
    snd(a, mk(kMsgRequestFrame, {int64_t(wa)}));
    snd(a, mk(kMsgDestroyWindow, {int64_t(wa)}));
    check("destruir-limpa-o-pedido", !C->needs_tick() && C->on_vsync(12000, 80) == 0 && good());
    drain();

    uint32_t ids[kMaxWindows], uids[kMaxWindows];
    const uint32_t nw = C->list_windows(ids, uids, kMaxWindows);
    check("lista-de-janelas", nw == C->total_windows() && nw == 1 && ids[0] == wb && uids[0] == 10001);
}

static void test_ctl_logic() {
    fresh();
    CtlLogic L(*C);
    const int a = active(10000), b = active(10001);
    const uint32_t wa = shown_win(a), wb = mkwin(b);

    check("bg-sem-transacao-roda-na-hora", L.on_message(mk(kCtlBackground, {int64_t(wb)}), T) &&
                                               C->wstate_of(wb) == kWinReclaimed);
    drain();
    check("sem-transacao", !L.in_txn() && L.held() == 0);

    check("begin", L.on_message(mk(kCtlBegin, {}), T) && L.in_txn());
    check("bg-retido", L.on_message(mk(kCtlBackground, {int64_t(wa)}), T) && L.held() == 1);
    check("fg-retido", L.on_message(mk(kCtlForeground, {int64_t(wb)}), T) && L.held() == 2);
    check("nada-roda-antes-do-end", C->action_count() == 0 && C->wstate_of(wa) == kWinLive &&
                                        C->wstate_of(wb) == kWinReclaimed);
    check("end", L.on_message(mk(kCtlEnd, {}), T) && !L.in_txn() && L.held() == 0);
    drain();
    size_t ibg = 99, ifg = 99;
    for (size_t i = 0; i < NA; i++) {
        if (A[i].kind == ActionKind::SnapshotCopy && A[i].win == wa) ibg = i;
        if (A[i].kind == ActionKind::Send && A[i].msg.type == kMsgWindowBuffers && A[i].win == wb) ifg = i;
    }
    check("executa-na-ordem", ibg < ifg && ifg != 99 && C->wstate_of(wa) == kWinReclaiming &&
                                  C->wstate_of(wb) == kWinLive && good());

    // exatamente 16 comandos passam
    const uint32_t wc = shown_win(b);
    drain();
    bool ok = L.on_message(mk(kCtlBegin, {}), T);
    for (uint32_t i = 0; i < kCtlTxnMax; i++) ok = ok && L.on_message(mk(kCtlBackground, {int64_t(wc)}), T);
    check("16-comandos", ok && L.held() == 16);
    check("16-executam", L.on_message(mk(kCtlEnd, {}), T) && C->wstate_of(wc) != kWinLive);
    drain();

    // o 17o derruba a transacao inteira, sem executar nada
    const uint32_t wd = shown_win(b);
    drain();
    ok = L.on_message(mk(kCtlBegin, {}), T);
    for (uint32_t i = 0; i < kCtlTxnMax; i++) ok = ok && L.on_message(mk(kCtlBackground, {int64_t(wd)}), T);
    check("16-antes-do-17", ok);
    check("17o-e-violacao", !L.on_message(mk(kCtlBackground, {int64_t(wd)}), T) && !L.in_txn() && L.held() == 0);
    check("17o-nao-executou", C->wstate_of(wd) == kWinLive && C->action_count() == 0);

    // violacoes
    check("begin-aninhado", L.on_message(mk(kCtlBegin, {}), T) && !L.on_message(mk(kCtlBegin, {}), T));
    L.reset();
    check("end-sem-begin", !L.on_message(mk(kCtlEnd, {}), T));
    check("tipo-que-nao-e-comando", !L.on_message(mk(kCtlUnresponsive, {5}), T) &&
                                        !L.on_message(mk(kCtlWindowNew, {5, 10000}), T));

    // janela que nao existe mais: corrida normal, ignorada
    check("janela-inexistente-ignorada", L.on_message(mk(kCtlBackground, {9999}), T) &&
                                             L.on_message(mk(kCtlForeground, {9999}), T) && C->action_count() == 0);
    check("txn-com-janela-inexistente", L.on_message(mk(kCtlBegin, {}), T) &&
                                            L.on_message(mk(kCtlForeground, {9999}), T) &&
                                            L.on_message(mk(kCtlEnd, {}), T) && good());

    // SNAPSHOT_READY sai do nucleo quando a copia termina
    drain();
    check("snapshot-ready", C->on_snapshot_done(wa, T));
    drain();
    check("snapshot-ready-acao", nk(ActionKind::SnapshotReady) == 1 && nsend(kMsgBuffersReclaimed) == 1 && good());
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == ActionKind::SnapshotReady) check("snapshot-ready-dados", A[i].win == wa && A[i].client == a);
}

// ---------------------------------------------------------------------------
// 3. Servidor: canal de controle por socket, temporizador, prazo, appsd lento
// ---------------------------------------------------------------------------

static const CoreConfig CFG = {1080, 2400, 60000};
static MemfdAllocator MA;
static Core CORE(CFG, &MA);
static Server SRV(CORE, nullptr);
static uint32_t g_uid = 10000;
static uint64_t g_now = 1000 * SEC;
static bool uid_tbl(int, void*, uint32_t* u) { *u = g_uid; return true; }
static uint64_t fake_clock() { return g_now; }

static int nfd() {
    DIR* d = opendir("/proc/self/fd");
    int n = 0;
    while (d && readdir(d)) n++;
    if (d) closedir(d);
    return n;
}

static void pump() {
    g_now += 5000000ull;
    for (int i = 0; i < 4; i++) SRV.poll(0);
}
static void spin() {  // sem avancar o relogio simulado
    for (int i = 0; i < 3; i++) SRV.poll(0);
}

static ssize_t rx_raw(int fd, uint8_t* buf, size_t cap, uint32_t* nfds) {
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(4 * sizeof(int))];
    struct iovec iov;
    iov.iov_base = buf;
    iov.iov_len = cap;
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = ctl;
    mh.msg_controllen = sizeof ctl;
    const ssize_t r = recvmsg(fd, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
    *nfds = 0;
    if (r < 0) return r;
    for (struct cmsghdr* cm = CMSG_FIRSTHDR(&mh); cm; cm = CMSG_NXTHDR(&mh, cm)) {
        if (cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS) continue;
        const size_t cnt = (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int);
        for (size_t i = 0; i < cnt; i++) {
            int f;
            memcpy(&f, CMSG_DATA(cm) + i * sizeof(int), sizeof f);
            close(f);
            (*nfds)++;
        }
    }
    return r;
}
static bool rx(int fd, Chan ch, Msg* m, uint32_t* nfds_out = nullptr) {
    uint8_t buf[kMsgMaxSize + 1];
    uint32_t nfds = 0;
    const ssize_t r = rx_raw(fd, buf, sizeof buf, &nfds);
    if (nfds_out) *nfds_out = nfds;
    if (r <= 0) return false;
    return msg_decode(ch, buf, size_t(r), nfds, Dir::ToClient, m) == DecodeError::Ok;
}
static int drain_fd(int fd) {
    int n = 0;
    uint8_t buf[kMsgMaxSize + 1];
    uint32_t nfds;
    while (rx_raw(fd, buf, sizeof buf, &nfds) > 0) n++;
    return n;
}
// Le tudo o que ha e diz se alguma mensagem tem esse tipo e v[0].
static bool saw(int fd, Chan ch, uint32_t type, int64_t v0, int64_t* v1 = nullptr) {
    bool found = false;
    Msg m;
    while (rx(fd, ch, &m))
        if (m.type == type && m.v[0] == v0) {
            found = true;
            if (v1) *v1 = m.v[1];
        }
    return found;
}
static bool is_eof(int fd) {
    uint8_t b;
    return recv(fd, &b, 1, MSG_DONTWAIT | MSG_PEEK) == 0;
}

static void tx_raw(int fd, const uint8_t* b, size_t n, int attach = -1) {
    struct iovec iov;
    iov.iov_base = const_cast<uint8_t*>(b);
    iov.iov_len = n;
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(sizeof(int))];
    if (attach >= 0) {
        memset(ctl, 0, sizeof ctl);
        mh.msg_control = ctl;
        mh.msg_controllen = sizeof ctl;
        struct cmsghdr* cm = CMSG_FIRSTHDR(&mh);
        cm->cmsg_level = SOL_SOCKET;
        cm->cmsg_type = SCM_RIGHTS;
        cm->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(cm), &attach, sizeof attach);
    }
    (void)sendmsg(fd, &mh, MSG_DONTWAIT | MSG_NOSIGNAL);
}
static void tx(int fd, const Msg& m, Chan ch = Chan::App) {
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (!msg_encode(ch, m, Dir::ToServer, b, sizeof b, &n)) { printf("tx: mensagem invalida\n"); exit(1); }
    tx_raw(fd, b, n);
}

static int pair(int* srv_end) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) != 0) { printf("socketpair falhou\n"); exit(1); }
    *srv_end = sv[0];
    return sv[1];
}
static int app(uint32_t uid, int* id) {
    int s;
    const int peer = pair(&s);
    g_uid = uid;
    const int c = SRV.add_client(s);
    if (id) *id = c;
    if (c < 0) { close(peer); return -1; }
    tx(peer, mk(kMsgHello, {2, 0}));
    pump();
    Msg m;
    if (!rx(peer, Chan::App, &m) || m.type != kMsgWelcome) { printf("sem WELCOME\n"); exit(1); }
    return peer;
}
static uint32_t make_win(int fd, int64_t w = 100, int64_t h = 200, uint32_t* gen = nullptr) {
    tx(fd, mk(kMsgCreateWindow, {w, h, 0}));
    pump();
    Msg m;
    uint32_t n = 0;
    while (rx(fd, Chan::App, &m, &n))
        if (m.type == kMsgWindowBuffers && n == 3) {
            if (gen) *gen = uint32_t(m.v[1]);
            return uint32_t(m.v[0]);
        }
    return 0;
}
static int appsd(uint32_t uid, bool* ok) {
    int s;
    const int peer = pair(&s);
    g_uid = uid;
    const bool r = SRV.add_ctl(s);
    if (ok) *ok = r;
    return peer;
}
static void ctx(int fd, uint32_t type, int64_t win = 0) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.v[0] = win;
    tx(fd, m, Chan::Ctl);
}
static void present_commit(int fd, uint32_t w, int64_t gen) {
    tx(fd, mk(kMsgCommit, {int64_t(w), gen, 0, 0, 0, 10, 10, 0}));
    pump();
    CORE.on_present(w);
    SRV.run_actions();
    drain_fd(fd);
}

static void test_server() {
    SRV.set_uid_fn(uid_tbl, nullptr);
    SRV.set_clock(fake_clock);
    const int fd0 = nfd();

    int idA = 0, idC = 0;
    const int fdA = app(10000, &idA);
    const int fdC = app(10002, &idC);
    const uint32_t wa = make_win(fdA), wc = make_win(fdC);
    check("apps-prontos", wa != 0 && wc != 0 && !SRV.ctl_connected());

    // ---- uid e conexao ----
    bool ok = true;
    int bad = appsd(10000, &ok);  // uid de app: recusado sem resposta
    check("uid-errado-recusado", !ok && !SRV.ctl_connected() && is_eof(bad));
    close(bad);
    bad = appsd(0, &ok);
    check("uid-0-recusado", !ok && !SRV.ctl_connected() && is_eof(bad));
    close(bad);

    int fdS = appsd(kDefaultAppsdUid, &ok);
    check("appsd-conecta", ok && SRV.ctl_connected());
    {
        // WINDOW_NEW para as janelas que ja existiam
        Msg m1, m2;
        const bool r1 = rx(fdS, Chan::Ctl, &m1), r2 = rx(fdS, Chan::Ctl, &m2);
        check("window-new-ao-conectar", r1 && r2 && m1.type == kCtlWindowNew && m2.type == kCtlWindowNew &&
                                            ((m1.v[0] == wa && m1.v[1] == 10000 && m2.v[0] == wc && m2.v[1] == 10002) ||
                                             (m1.v[0] == wc && m1.v[1] == 10002 && m2.v[0] == wa && m2.v[1] == 10000)));
        check("so-duas-window-new", drain_fd(fdS) == 0);
    }
    int dup_conn = appsd(kDefaultAppsdUid, &ok);
    check("segundo-appsd-recusado", !ok && is_eof(dup_conn) && SRV.ctl_connected());
    close(dup_conn);
    check("canal-do-primeiro-segue", (ctx(fdS, kCtlBegin), ctx(fdS, kCtlEnd), spin(), SRV.ctl_connected()));

    // ---- avisos ao appsd ----
    uint32_t wa2 = make_win(fdA);
    check("window-new-ao-criar", wa2 != 0 && saw(fdS, Chan::Ctl, kCtlWindowNew, wa2));
    tx(fdA, mk(kMsgDestroyWindow, {int64_t(wa2)}));
    pump();
    check("window-gone-ao-destruir", saw(fdS, Chan::Ctl, kCtlWindowGone, wa2));

    // ---- BACKGROUND / FOREGROUND ----
    present_commit(fdA, wa, 0);
    ctx(fdS, kCtlBackground, wc);  // sem quadro exibido: recolhe na hora
    pump();
    check("bg-imediato", CORE.wstate_of(wc) == kWinReclaimed && saw(fdC, Chan::App, kMsgBuffersReclaimed, wc));

    // troca de apps numa transacao: nada acontece antes do CTL_END
    ctx(fdS, kCtlBegin);
    ctx(fdS, kCtlBackground, wa);
    ctx(fdS, kCtlForeground, wc);
    pump();
    check("txn-retida", CORE.wstate_of(wa) == kWinLive && CORE.wstate_of(wc) == kWinReclaimed &&
                            drain_fd(fdA) == 0 && drain_fd(fdC) == 0 && SRV.ctl_connected());
    ctx(fdS, kCtlEnd);
    pump();
    int64_t gen = -1;
    check("txn-executada", CORE.wstate_of(wa) == kWinReclaiming && CORE.wstate_of(wc) == kWinLive &&
                               saw(fdC, Chan::App, kMsgWindowBuffers, wc, &gen) && gen == 1);

    CORE.on_snapshot_done(wa, g_now);  // o compositor (fatia 4) fara isto
    SRV.run_actions();
    check("snapshot-ready-ao-appsd", saw(fdS, Chan::Ctl, kCtlSnapshotReady, wa));
    check("reclaimed-ao-app", saw(fdA, Chan::App, kMsgBuffersReclaimed, wa));

    ctx(fdS, kCtlForeground, wa);
    pump();
    check("fg-imediato", CORE.wstate_of(wa) == kWinLive && saw(fdA, Chan::App, kMsgWindowBuffers, wa, &gen) && gen == 1);

    // ---- temporizador de FRAME ----
    present_commit(fdA, wa, 1);
    present_commit(fdC, wc, 1);
    pump();
    check("timer-desarmado-sem-pedido", !SRV.timer_armed());
    tx(fdA, mk(kMsgRequestFrame, {int64_t(wa)}));
    pump();
    check("timer-armado-com-pedido", SRV.timer_armed());
    int64_t seq = 0;
    bool got = false;
    for (int i = 0; i < 40 && !got; i++) {
        SRV.poll(20);
        got = saw(fdA, Chan::App, kMsgFrame, wa, &seq);
    }
    check("frame-chega-no-tique", got && seq >= 1);
    SRV.poll(0);
    check("timer-desarma-depois", !SRV.timer_armed());
    bool extra = false;
    for (int i = 0; i < 5; i++) {
        SRV.poll(20);
        extra = extra || saw(fdA, Chan::App, kMsgFrame, wa) || saw(fdC, Chan::App, kMsgFrame, wc);
    }
    check("sem-pedido-sem-frame-no-socket", !extra);

    tx(fdA, mk(kMsgRequestFrame, {int64_t(wa)}));
    tx(fdC, mk(kMsgRequestFrame, {int64_t(wc)}));
    pump();
    bool ga = false, gc = false;
    for (int i = 0; i < 40 && !(ga && gc); i++) {
        SRV.poll(20);
        ga = ga || saw(fdA, Chan::App, kMsgFrame, wa);
        gc = gc || saw(fdC, Chan::App, kMsgFrame, wc);
    }
    check("dois-apps-um-tique", ga && gc);
    SRV.poll(0);

    // ---- prazo de resposta pelo temporizador (relogio simulado) ----
    int idD = 0;
    const int fdD = app(10003, &idD);
    const uint32_t wd = make_win(fdD);
    drain_fd(fdS);
    ctx(fdS, kCtlBackground, wd);
    pump();
    ctx(fdS, kCtlForeground, wd);
    pump();
    check("prazo-corre-so-depois-do-fg", SRV.timer_armed() && drain_fd(fdD) >= 1);
    g_now += 5 * SEC + 100000000ull;
    bool unresp = false;
    for (int i = 0; i < 40 && !unresp; i++) {
        SRV.poll(20);
        unresp = saw(fdS, Chan::Ctl, kCtlUnresponsive, wd);
    }
    check("unresponsive-ao-appsd", unresp && !is_eof(fdD));
    g_now += 10 * SEC;
    bool gone = false;
    for (int i = 0; i < 40 && !gone; i++) {
        SRV.poll(20);
        gone = saw(fdS, Chan::Ctl, kCtlWindowGone, wd);
    }
    check("app-parado-desconectado", gone && is_eof(fdD));
    close(fdD);

    // ---- violacoes derrubam so o canal ----
    const uint32_t nclients = SRV.client_count();
    auto reconnect = [&](const char* name, uint32_t expect_windows) {
        close(fdS);
        fdS = appsd(kDefaultAppsdUid, &ok);
        int n = 0;
        Msg m;
        while (rx(fdS, Chan::Ctl, &m)) n += m.type == kCtlWindowNew;
        check(name, ok && SRV.ctl_connected() && uint32_t(n) == expect_windows);
    };
    ctx(fdS, kCtlEnd);
    spin();
    check("end-sem-begin-derruba-o-canal", !SRV.ctl_connected() && SRV.client_count() == nclients && CORE.check_invariants());
    reconnect("reconecta-e-recebe-window-new", CORE.total_windows());

    {
        uint8_t junk[3] = {1, 2, 3};
        tx_raw(fdS, junk, sizeof junk);
        spin();
        check("lixo-derruba-o-canal", !SRV.ctl_connected() && SRV.client_count() == nclients);
        reconnect("reconecta-1", CORE.total_windows());

        uint8_t b[16];
        const size_t n = raw(b, kCtlBegin, {});
        int dummy[2];
        if (pipe(dummy) != 0) { printf("pipe falhou\n"); exit(1); }
        tx_raw(fdS, b, n, dummy[0]);
        spin();
        check("fd-no-canal-derruba", !SRV.ctl_connected() && SRV.client_count() == nclients);
        close(dummy[0]);
        close(dummy[1]);
        reconnect("reconecta-2", CORE.total_windows());

        const size_t h = raw(b, kMsgHello, {2, 0});
        tx_raw(fdS, b, h);
        spin();
        check("mensagem-de-app-no-ctl-derruba", !SRV.ctl_connected() && SRV.client_count() == nclients);
        reconnect("reconecta-3", CORE.total_windows());

        tx_raw(fdS, nullptr, 0);  // datagrama vazio
        spin();
        check("vazio-derruba", !SRV.ctl_connected());
        reconnect("reconecta-4", CORE.total_windows());

        // 17 comandos: derruba o canal e nada roda
        ctx(fdS, kCtlBegin);
        for (uint32_t i = 0; i <= kCtlTxnMax; i++) ctx(fdS, kCtlBackground, wa);
        spin();
        check("17o-comando-derruba", !SRV.ctl_connected() && CORE.wstate_of(wa) == kWinLive);
        reconnect("reconecta-5", CORE.total_windows());
    }

    // ---- appsd que nao le ----
    {
        int idE = 0;
        const int fdE = app(10004, &idE);
        int iters = 0;
        for (; iters < 6000 && SRV.ctl_connected(); iters++) {
            uint32_t w = make_win(fdE);
            tx(fdE, mk(kMsgDestroyWindow, {int64_t(w)}));
            pump();
            drain_fd(fdE);
        }
        printf("   appsd lento derrubado apos %d ciclos\n", iters);
        check("appsd-lento-derrubado", !SRV.ctl_connected());
        check("app-segue-vivo", make_win(fdE) != 0 && SRV.client_count() >= 3 && CORE.check_invariants());
        reconnect("reconecta-depois-do-lento", CORE.total_windows());
        close(fdE);
        pump();
    }

    // ---- fuzzer do canal ----
    {
        int idX = 0, idY = 0;
        const int fdX = app(10005, &idX), fdY = app(10006, &idY);
        uint32_t ids[4];
        ids[0] = make_win(fdX);
        ids[1] = make_win(fdX);
        ids[2] = make_win(fdY);
        ids[3] = make_win(fdY);
        present_commit(fdX, ids[0], 0);
        present_commit(fdY, ids[2], 0);
        drain_fd(fdS);
        size_t drops = 0, windows_bg = 0, windows_fg = 0;
        bool inv = true;
        for (int i = 0; i < 4000; i++) {
            uint8_t b[64];
            size_t n = 0;
            const uint64_t mode = rnd() % 4;
            if (mode == 0) {
                n = rnd() % 40;
                for (size_t k = 0; k < n; k++) b[k] = uint8_t(rnd());
            } else {
                const uint32_t t = 1 + uint32_t(rnd() % 4);
                const uint32_t win = rnd() % 5 ? ids[rnd() % 4] : uint32_t(rnd() % 3 ? 9999 : 0);
                n = (t == kCtlBegin || t == kCtlEnd) ? raw(b, t, {}) : raw(b, t, {win});
                if (mode == 3) b[rnd() % n] ^= uint8_t(1u << (rnd() % 8));
            }
            tx_raw(fdS, b, n);
            spin();
            if (i % 7 == 0)
                for (uint32_t w : ids) {
                    CORE.on_snapshot_done(w, g_now);
                    SRV.run_actions();
                }
            windows_bg += drain_fd(fdX) + drain_fd(fdY);
            windows_fg += drain_fd(fdS);
            if (!SRV.ctl_connected()) {
                drops++;
                close(fdS);
                fdS = appsd(kDefaultAppsdUid, &ok);
                inv = inv && ok;
                drain_fd(fdS);
            }
            if (i % 50 == 0) inv = inv && CORE.check_invariants() && MA.live() == long(CORE.live_handles());
        }
        printf("   fuzzer do canal: %zu quedas do canal, %zu msgs aos apps, %zu ao appsd\n", drops, windows_bg, windows_fg);
        check("fuzzer-ctl-invariantes", inv && CORE.check_invariants() && SRV.client_count() >= 2);
        check("fuzzer-ctl-alcanca", drops > 100);
        close(fdX);
        close(fdY);
        pump();
    }

    // ---- limpeza ----
    close(fdA);
    close(fdC);
    close(fdS);
    pump();
    check("limpo", SRV.client_count() == 0 && !SRV.ctl_connected() && CORE.total_windows() == 0 &&
                       MA.live() == 0 && CORE.live_handles() == 0 && nfd() == fd0);
}

// Muitas janelas antes de o appsd conectar: o burst de WINDOW_NEW cabe.
static void test_burst() {
    struct rlimit rl;
    getrlimit(RLIMIT_NOFILE, &rl);
    int apps = 24;
    const long budget = long(rl.rlim_cur) - 150;
    if (budget < apps * 26) apps = int(budget / 26);
    if (apps < 2) { printf("burst: limite de fds muito baixo, pulado\n"); return; }
    int fds[32];
    uint32_t total = 0;
    for (int i = 0; i < apps; i++) {
        fds[i] = app(10100 + uint32_t(i), nullptr);
        for (int k = 0; k < int(kMaxWindowsPerUid); k++) total += make_win(fds[i], 10, 10) != 0;
    }
    bool ok = false;
    const int fdS = appsd(kDefaultAppsdUid, &ok);
    int n = 0;
    uint32_t seen[kMaxWindows];
    Msg m;
    bool distinct = true;
    while (rx(fdS, Chan::Ctl, &m)) {
        for (int j = 0; j < n; j++) distinct = distinct && seen[j] != m.v[0];
        if (m.type == kCtlWindowNew && n < int(kMaxWindows)) seen[n++] = uint32_t(m.v[0]);
    }
    printf("   burst: %d apps, %u janelas, %d WINDOW_NEW\n", apps, total, n);
    check("burst-de-window-new", ok && SRV.ctl_connected() && uint32_t(n) == total && distinct && total == uint32_t(apps) * kMaxWindowsPerUid);
    close(fdS);
    for (int i = 0; i < apps; i++) close(fds[i]);
    pump();
    check("burst-limpo", SRV.client_count() == 0 && CORE.total_windows() == 0 && MA.live() == 0);
}

// Socket de verdade com SO_PEERCRED (so se o uid atual for de sistema).
static void test_real_socket() {
    if (getuid() >= kSystemUidLimit) {
        printf("   socket real pulado: uid %u nao e de sistema (listen_ctl exige uid de sistema)\n", unsigned(getuid()));
        return;
    }
    // TMPDIR: o /tmp do Termux nao e gravavel.
    const char* tmp = getenv("TMPDIR");
    char dir[96];
    snprintf(dir, sizeof dir, "%s/ddsctlXXXXXX", tmp && *tmp ? tmp : "/tmp");
    if (!mkdtemp(dir)) { printf("mkdtemp falhou em %s (defina TMPDIR para uma pasta gravavel)\n", dir); exit(1); }
    char path[128];
    snprintf(path, sizeof path, "%s/ctl.sock", dir);
    SRV.set_uid_fn(peercred_uid, nullptr);
    check("listen-ctl-recusa-uid-de-app", !SRV.listen_ctl(path, 10000));
    check("listen-ctl-recusa-uid-de-app-19999", !SRV.listen_ctl(path, 19999));
    // outro uid de sistema: o nosso e recusado
    check("listen-ctl", SRV.listen_ctl(path, getuid() + 1 < kSystemUidLimit ? getuid() + 1 : 0));
    auto dial = [&]() {
        const int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
        struct sockaddr_un sa;
        memset(&sa, 0, sizeof sa);
        sa.sun_family = AF_UNIX;
        memcpy(sa.sun_path, path, strlen(path));
        if (connect(s, (struct sockaddr*)&sa, sizeof sa) != 0) { close(s); return -1; }
        return s;
    };
    int s = dial();
    check("socket-uid-errado-recusado", s >= 0);
    for (int i = 0; i < 5; i++) SRV.poll(20);
    check("peercred-recusa-sem-resposta", !SRV.ctl_connected() && is_eof(s));
    close(s);
    SRV.close_ctl_listener();
    check("listen-ctl-nosso-uid", SRV.listen_ctl(path, getuid()));
    s = dial();
    for (int i = 0; i < 5; i++) SRV.poll(20);
    check("peercred-aceita-o-uid-certo", s >= 0 && SRV.ctl_connected());
    close(s);
    for (int i = 0; i < 5; i++) SRV.poll(20);
    check("fechou-o-canal", !SRV.ctl_connected());
    SRV.close_ctl_listener();
    check("socket-removido", access(path, F_OK) != 0);
    rmdir(dir);
    SRV.set_uid_fn(uid_tbl, nullptr);
}

int main() {
    test_table();
    test_frames();
    test_ctl_logic();
    delete C;
    C = nullptr;
    test_server();
    test_burst();
    test_real_socket();
    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
