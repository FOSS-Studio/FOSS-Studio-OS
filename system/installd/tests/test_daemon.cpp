// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O laco do installd de ponta a ponta: daemon_run num processo filho, clientes de verdade no socket.
#include "fixture.h"
#include "daemon.h"
#include "install.h"
#include "instctl.h"
#include "msg.h"

#include <errno.h>
#include <initializer_list>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

// O uid "do par" vem de um arquivo (o daemon roda noutro processo, entao uma variavel nao serve).
static char g_uid_file[300];
static void set_peer_uid(uint32_t u) {
    char t[32];
    const int n = snprintf(t, sizeof t, "%u", unsigned(u));
    Fixture::wr(g_uid_file, t, size_t(n), 0600);
}
static bool fake_uid(int, void* ctx, uint32_t* uid) {
    char t[32] = {0};
    const int f = open(static_cast<const char*>(ctx), O_RDONLY);
    if (f < 0) return false;
    const ssize_t r = read(f, t, sizeof t - 1);
    close(f);
    if (r <= 0) return false;
    *uid = uint32_t(strtoul(t, nullptr, 10));
    return true;
}
static bool failing_uid(int, void*, uint32_t*) { return false; }

static int connect_to(const char* path) {
    const int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof a.sun_path) return -1;
    memcpy(a.sun_path, path, strlen(path));
    if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) { close(s); return -1; }
    return s;
}

// Manda bytes crus (com no maximo um fd) e le a resposta decodificada. false se nao veio RESULT valido.
static bool ask_raw(const char* sock, const uint8_t* b, size_t n, int fd, InstMsg* res, int* rawlen = nullptr) {
    const int s = connect_to(sock);
    if (s < 0) return false;
    struct iovec iov = {const_cast<uint8_t*>(b), n};
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(sizeof(int) * 2)];
    if (fd >= 0) {
        int fds[2] = {fd, fd};
        memset(ctl, 0, sizeof ctl);
        mh.msg_control = ctl;
        mh.msg_controllen = CMSG_SPACE(sizeof(int) * (fd >= 0 ? 2 : 1));
        struct cmsghdr* c = CMSG_FIRSTHDR(&mh);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int) * 2);
        memcpy(CMSG_DATA(c), fds, sizeof fds);
    }
    if (sendmsg(s, &mh, MSG_NOSIGNAL) < 0) { close(s); return false; }
    struct pollfd p = {s, POLLIN, 0};
    if (poll(&p, 1, 20000) <= 0) { close(s); return false; }
    uint8_t rb[kInstMaxSize + 1];
    const ssize_t r = recv(s, rb, sizeof rb, 0);
    close(s);
    if (rawlen) *rawlen = int(r);
    if (r <= 0) return false;
    return inst_decode(rb, size_t(r), 0, InstDir::ToClient, res) == InstDecodeError::Ok;
}

static bool encode(const InstMsg& m, uint8_t* b, size_t* n) { return inst_encode(m, InstDir::ToServer, b, kInstMaxSize, n); }

static int run_instctl(const char* sock, std::initializer_list<const char*> args, char* out, size_t cap, char* err, size_t ecap) {
    const char* v[16] = {"instctl", "-s", sock};
    int n = 3;
    for (const char* a : args) v[n++] = a;
    char po[400], pe[400];
    snprintf(po, sizeof po, "%s.out", sock);
    snprintf(pe, sizeof pe, "%s.err", sock);
    const int fo = open(po, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    const int fe = open(pe, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    const int rc = instctl_run(n, const_cast<char**>(v), fo, fe, 30000);
    close(fo);
    close(fe);
    auto rd = [](const char* p, char* b, size_t c) {
        const int f = open(p, O_RDONLY);
        ssize_t r = f >= 0 ? read(f, b, c - 1) : 0;
        if (f >= 0) close(f);
        b[r > 0 ? r : 0] = 0;
    };
    rd(po, out, cap);
    rd(pe, err, ecap);
    return rc;
}

static bool wait_socket(const char* path) {
    for (int i = 0; i < 200; i++) {
        const int s = connect_to(path);
        if (s >= 0) { close(s); return true; }
        usleep(25000);
    }
    return false;
}

static pid_t start_daemon(const DaemonConfig& cfg) {
    const pid_t p = fork();
    if (p == 0) {
        const int rc = daemon_run(cfg);
        _exit(rc);
    }
    return p;
}

static bool stop_daemon(pid_t p, int* rc) {
    kill(p, SIGTERM);
    int st = 0;
    for (int i = 0; i < 200; i++) {
        if (waitpid(p, &st, WNOHANG) == p) { *rc = WIFEXITED(st) ? WEXITSTATUS(st) : -1; return true; }
        usleep(25000);
    }
    kill(p, SIGKILL);
    waitpid(p, &st, 0);
    return false;
}

static bool exists(const char* root, const char* rel) {
    char p[500];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    struct stat st;
    return lstat(p, &st) == 0;
}

int main() {
    Fixture fx;
    if (!fx.init()) { printf("FALHOU init\n"); return 1; }
    char pkg[300], pkg2[300], root[300], sock[300];
    check("monta-pacotes", fx.make_pkg("br.exemplo.app", "1.0.0", 1, 200, pkg, sizeof pkg) &&
                               fx.make_pkg("br.exemplo.dois", "1.0.0", 2, 5, pkg2, sizeof pkg2));
    fx.new_root(root, sizeof root);
    snprintf(sock, sizeof sock, "%s/installd.sock", fx.base);
    const bool root_user = getuid() == 0;

    DaemonConfig cfg;
    cfg.socket_path = sock;
    cfg.worker.root = root;
    cfg.worker.do_chown = root_user;
    cfg.worker.decoder_uid = root_user ? 1004 : 0;
    cfg.worker.decoder_gid = cfg.worker.decoder_uid;
    if (FX_LAX_CHILD) { cfg.worker.seccomp = false; cfg.worker.decoder_as_limit = 0; }
    cfg.uid_fn = fake_uid;
    snprintf(g_uid_file, sizeof g_uid_file, "%s/peer-uid", fx.base);
    set_peer_uid(1000);
    cfg.uid_ctx = g_uid_file;
    cfg.recv_timeout_ms = 500;
    cfg.test_worker_sleep_ms = 0;
    cfg.log_fd = open("/dev/null", O_WRONLY);

    // socket velho (arquivo qualquer no caminho) e substituido
    Fixture::wr(sock, "velho", 5, 0600);
    pid_t d = start_daemon(cfg);
    check("sobe-e-escuta", wait_socket(sock));
    {
        struct stat st;
        check("socket-modo-0666", stat(sock, &st) == 0 && S_ISSOCK(st.st_mode) && (st.st_mode & 0777) == 0666);
    }

    char out[400], err[400];
    int rc = run_instctl(sock, {"install", pkg}, out, sizeof out, err, sizeof err);
    check("instctl-instala", rc == kInstctlOk && strstr(out, "uid ") != nullptr);
    const uint32_t uid = fx_uid_of(root, "br.exemplo.app");
    check("registro-gravado", uid >= 10000);
    check("dados-criados", exists(root, "data/br.exemplo.app"));

    rc = run_instctl(sock, {"install", pkg}, out, sizeof out, err, sizeof err);
    check("instctl-recusa-repetido", rc == kInstctlRefused && strstr(err, "recusado") != nullptr);
    rc = run_instctl(sock, {"install", pkg2}, out, sizeof out, err, sizeof err);
    check("instala-outro", rc == kInstctlOk);
    rc = run_instctl(sock, {"remove", "br.exemplo.dois", "--keep-data"}, out, sizeof out, err, sizeof err);
    check("instctl-remove-mantendo-dados", rc == kInstctlOk && exists(root, "data/br.exemplo.dois"));
    rc = run_instctl(sock, {"remove", "br.exemplo.app"}, out, sizeof out, err, sizeof err);
    check("instctl-remove", rc == kInstctlOk && !exists(root, "data/br.exemplo.app") && fx_uid_of(root, "br.exemplo.app") == 0);
    rc = run_instctl(sock, {"remove", "br.exemplo.app"}, out, sizeof out, err, sizeof err);
    check("remove-de-novo-recusa", rc == kInstctlRefused);
    rc = run_instctl(sock, {"remove", "ID/Invalido"}, out, sizeof out, err, sizeof err);
    check("remove-id-invalido-barrado-no-cliente", rc == kInstctlUsage);

    // mensagens cruas malformadas
    {
        InstMsg res;
        uint8_t b[kInstMaxSize];
        size_t n = 0;
        const uint8_t junk[3] = {1, 2, 3};
        int raw = 0;
        bool got = ask_raw(sock, junk, sizeof junk, -1, &res, &raw);
        check("lixo-curto-nao-derruba", (got && res.code == kInstBadRequest) || !got);
        const uint8_t big[64] = {0xFF, 0xFF};
        got = ask_raw(sock, big, sizeof big, -1, &res);
        check("tipo-desconhecido-nao-derruba", (got && res.code == kInstBadRequest) || !got);

        InstMsg m;
        memset(&m, 0, sizeof m);
        m.type = kInstInstall;
        encode(m, b, &n);
        got = ask_raw(sock, b, n, -1, &res);
        check("install-sem-fd-recusado", got && res.code == kInstBadRequest);
        const int fd = open(pkg2, O_RDONLY);
        got = ask_raw(sock, b, n, fd, &res);  // dois fds
        check("install-com-dois-fds-recusado", got && res.code == kInstBadRequest);
        close(fd);
        memset(&m, 0, sizeof m);
        m.type = kInstRemove;
        snprintf(m.id, sizeof m.id, "br.exemplo.dois");
        encode(m, b, &n);
        const int fd2 = open(pkg2, O_RDONLY);
        got = ask_raw(sock, b, n, fd2, &res);  // REMOVE nao leva fd
        check("remove-com-fd-recusado", got && res.code == kInstBadRequest);
        close(fd2);
        check("remove-recusado-nao-removeu", exists(root, "data/br.exemplo.dois"));
        // cliente que conecta e some: o laco segue atendendo
        const int s = connect_to(sock);
        close(s);
        const int s2 = connect_to(sock);  // conecta e fica mudo ate o timeout
        usleep(800000);
        close(s2);
        rc = run_instctl(sock, {"remove", "br.exemplo.dois"}, out, sizeof out, err, sizeof err);
        check("segue-atendendo-depois-de-cliente-mudo", rc == kInstctlOk);
    }

    int drc = -1;
    check("sigterm-para-limpo", stop_daemon(d, &drc) && drc == 0);
    {
        struct stat st;
        check("socket-removido-ao-parar", stat(sock, &st) != 0);
    }

    // quem nao e de sistema
    {
        set_peer_uid(10050);
        d = start_daemon(cfg);
        check("sobe-de-novo", wait_socket(sock));
        rc = run_instctl(sock, {"install", pkg}, out, sizeof out, err, sizeof err);
        check("uid-de-app-negado", rc == kInstctlRefused && strstr(err, "negado") != nullptr && fx_uid_of(root, "br.exemplo.app") == 0);
        set_peer_uid(9999);
        rc = run_instctl(sock, {"install", pkg}, out, sizeof out, err, sizeof err);
        check("uid-9999-ainda-e-sistema", rc == kInstctlOk);
        set_peer_uid(10000);
        rc = run_instctl(sock, {"remove", "br.exemplo.app"}, out, sizeof out, err, sizeof err);
        check("uid-10000-nao-remove", rc == kInstctlRefused && fx_uid_of(root, "br.exemplo.app") != 0);
        check("para-de-novo", stop_daemon(d, &drc) && drc == 0);
    }
    // nao consegue ler o uid do par: nega
    {
        DaemonConfig c2 = cfg;
        c2.uid_fn = failing_uid;
        d = start_daemon(c2);
        check("sobe-com-uid-que-falha", wait_socket(sock));
        rc = run_instctl(sock, {"remove", "br.exemplo.app"}, out, sizeof out, err, sizeof err);
        check("sem-uid-do-par-nega", rc == kInstctlRefused && fx_uid_of(root, "br.exemplo.app") != 0);
        check("para-mais-uma", stop_daemon(d, &drc) && drc == 0);
    }
    // ocupado: o worker demora; o segundo pedido recebe Busy na hora
    {
        set_peer_uid(1000);
        DaemonConfig c3 = cfg;
        c3.test_worker_sleep_ms = 1500;
        d = start_daemon(c3);
        check("sobe-lento", wait_socket(sock));
        const pid_t c = fork();
        if (c == 0) {
            char o[200], e[200];
            _exit(run_instctl(sock, {"remove", "br.exemplo.app"}, o, sizeof o, e, sizeof e));
        }
        usleep(300000);
        rc = run_instctl(sock, {"install", pkg2}, out, sizeof out, err, sizeof err);
        check("ocupado-responde-na-hora", rc == kInstctlRefused && strstr(err, "ocupado") != nullptr);
        int st = 0;
        waitpid(c, &st, 0);
        check("o-primeiro-terminou-bem", WIFEXITED(st) && WEXITSTATUS(st) == kInstctlOk && fx_uid_of(root, "br.exemplo.app") == 0);
        rc = run_instctl(sock, {"install", pkg2}, out, sizeof out, err, sizeof err);
        check("livre-de-novo", rc == kInstctlOk);
        check("para-lento", stop_daemon(d, &drc) && drc == 0);
    }
    // caminho de socket impossivel
    {
        DaemonConfig c4 = cfg;
        char bad[300];
        snprintf(bad, sizeof bad, "%s/nao/existe/s.sock", fx.base);
        c4.socket_path = bad;
        check("socket-impossivel-retorna-1", daemon_run(c4) == 1);
    }
    // argumentos
    {
        DaemonConfig c5;
        char a0[] = "installd", a1[] = "/r", a2[] = "/s", a3[] = "1004", a4[] = "0", a5[] = "x";
        char* v1[] = {a0, a1, a2};
        char* v2[] = {a0, a1, a2, a3};
        char* v3[] = {a0, a1, a2, a4};
        char* v4[] = {a0, a1, a2, a5};
        char* v5[] = {a0, a1};
        check("args-dois", daemon_parse_args(3, v1, &c5) && c5.worker.decoder_uid == 0);
        check("args-com-uid", daemon_parse_args(4, v2, &c5) && c5.worker.decoder_uid == 1004);
        check("args-uid-zero-recusado", !daemon_parse_args(4, v3, &c5));
        check("args-uid-lixo-recusado", !daemon_parse_args(4, v4, &c5));
        check("args-faltando-recusado", !daemon_parse_args(2, v5, &c5));
    }

    fx.cleanup();
    if (failures) printf("%d teste(s) falharam\n", failures);
    else printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
