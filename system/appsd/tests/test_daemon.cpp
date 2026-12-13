// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// daemon.h de ponta a ponta: o laco roda num processo filho (fork), com sockets de verdade, um
// "spawnd" de mentira neste processo e o registro numa pasta temporaria. O uid dos clientes
// vem de uma memoria compartilhada (o SO_PEERCRED real so da o do proprio teste). No fim o
// binario appsd inteiro e subido e parado.
#include "daemon.h"

#include "fixture.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
static int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}
static void safe_kill(pid_t pid, int sig) {
    if (pid > 1) ::kill(pid, sig);
}

static volatile uint32_t* g_uid;  // compartilhado com o filho
static bool uid_fn(int, void*, uint32_t* u) { *u = *g_uid; return true; }
static volatile sig_atomic_t g_stop = 0;
static void on_term(int) { g_stop = 1; }

static std::string g_dir, g_sock, g_spawnd, g_root;

static SpMsg sp(uint32_t type, uint32_t uid) {
    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.uid = uid;
    return m;
}
static BgMsg bg(uint32_t type, uint32_t kind, uint32_t uid) {
    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.kind = kind;
    m.uid = uid;
    return m;
}

// ---- lado do "spawnd" de mentira
static int g_lis = -1;  // escuta
static int g_sd = -1;   // conexao aceita
static bool spawnd_listen() {
    g_lis = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, g_spawnd.c_str(), g_spawnd.size());
    unlink(g_spawnd.c_str());
    return bind(g_lis, (struct sockaddr*)&sa, sizeof sa) == 0 && listen(g_lis, 4) == 0 && fcntl(g_lis, F_SETFL, O_NONBLOCK) == 0;
}
static bool spawnd_accept(int ms) {
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        const int fd = accept(g_lis, nullptr, nullptr);
        if (fd >= 0) { g_sd = fd; return true; }
        usleep(5000);
    }
    return false;
}
static bool spawnd_recv(SpMsg* m, int ms) {
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        uint8_t b[kSpMaxSize + 8];
        const ssize_t n = recv(g_sd, b, sizeof b, MSG_DONTWAIT);
        if (n > 0) return sp_decode(b, size_t(n), 0, SpDir::ToServer, m) == SpDecodeError::Ok;
        if (n == 0) return false;
        usleep(2000);
    }
    return false;
}
static void spawnd_send(const SpMsg& m) {
    uint8_t b[kSpMaxSize];
    size_t n = 0;
    if (sp_encode(m, SpDir::ToClient, b, sizeof b, &n)) (void)!send(g_sd, b, n, MSG_NOSIGNAL);
}

// ---- lado dos apps
static int connect_app(uint32_t uid) {
    *g_uid = uid;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, g_sock.c_str(), g_sock.size());
    const int64_t end = now_ms() + 3000;
    while (connect(fd, (struct sockaddr*)&sa, sizeof sa) != 0) {
        if (now_ms() > end) { close(fd); return -1; }
        usleep(5000);
    }
    return fd;
}
static bool send_bg(int fd, const BgMsg& m) {
    uint8_t b[kBgMaxSize];
    size_t n = 0;
    return bg_encode(m, BgDir::ToServer, b, sizeof b, &n) && send(fd, b, n, MSG_NOSIGNAL) == ssize_t(n);
}
// 1 = lida, 0 = nada no prazo, -1 = fechada
static int recv_bg(int fd, BgMsg* m, int ms) {
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        uint8_t b[kBgMaxSize + 8];
        const ssize_t n = recv(fd, b, sizeof b, MSG_DONTWAIT);
        if (n > 0) return bg_decode(b, size_t(n), 0, BgDir::ToClient, m) == BgDecodeError::Ok ? 1 : -2;
        if (n == 0) return -1;
        usleep(2000);
    }
    return 0;
}
// Pede OPEN e espera o OPEN_RESULT. 0xFFFF se nao veio.
static uint32_t open_code(int fd, uint32_t uid, int ms = 1500) {
    BgMsg r;
    if (!send_bg(fd, bg(kBgOpen, 0, uid))) return 0xFFFE;
    return recv_bg(fd, &r, ms) == 1 && r.type == kBgOpenResult && r.uid == uid ? r.code : 0xFFFF;
}

static pid_t start_daemon(int log_fd) {
    const pid_t pid = fork();
    if (pid == 0) {
        struct sigaction sa;
        memset(&sa, 0, sizeof sa);
        sa.sa_handler = on_term;
        sigaction(SIGTERM, &sa, nullptr);
        {  // como sob o init: os sinais de parada ja chegam bloqueados
            sigset_t inh;
            sigemptyset(&inh);
            sigaddset(&inh, SIGTERM);
            sigaddset(&inh, SIGINT);
            sigprocmask(SIG_BLOCK, &inh, nullptr);
        }
        DaemonConfig cfg;
        cfg.root = g_root.c_str();
        cfg.socket_path = g_sock.c_str();
        cfg.spawnd_path = g_spawnd.c_str();
        cfg.reconnect_ms = 50;
        cfg.uid_fn = uid_fn;
        cfg.log_fd = log_fd;
        _exit(daemon_run(cfg, &g_stop));
    }
    return pid;
}
static bool wait_exit(pid_t pid, int* code, int ms) {
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        int st = 0;
        if (waitpid(pid, &st, WNOHANG) == pid) {
            *code = WIFEXITED(st) ? WEXITSTATUS(st) : 128 + WTERMSIG(st);
            return true;
        }
        usleep(5000);
    }
    return false;
}

static void test_args() {
    DaemonConfig c;
    char a0[] = "appsd", a1[] = "/", a2[] = "/s", a3[] = "/p", e[] = "", a4[] = "x";
    char* ok[] = {a0, a1, a2, a3};
    check("args-ok", daemon_parse_args(4, ok, &c) && !strcmp(c.root, "/") && !strcmp(c.socket_path, "/s") && !strcmp(c.spawnd_path, "/p"));
    char* few[] = {a0, a1, a2};
    char* many[] = {a0, a1, a2, a3, a4};
    char* empty[] = {a0, a1, e, a3};
    check("args-poucos", !daemon_parse_args(3, few, &c));
    check("args-demais", !daemon_parse_args(5, many, &c));
    check("args-vazio", !daemon_parse_args(4, empty, &c));
    DaemonConfig n;
    check("sem-config-nao-sobe", daemon_run(n, &g_stop) == 1);
}

static void test_flow() {
    int lp[2];
    (void)!pipe(lp);
    fcntl(lp[0], F_SETFL, O_NONBLOCK);
    const pid_t pid = start_daemon(lp[1]);
    check("filho-subiu", pid > 1);

    // 1. sem spawnd
    int a = connect_app(1000);  // uid de sistema
    check("conecta", a >= 0);
    check("app-parado-sem-spawnd-falha", open_code(a, 10000) == kOpenFailed);
    check("nao-instalado-3", open_code(a, 10009) == kOpenNotInstalled);
    check("uid-fora-da-faixa-2", open_code(a, 5) == kOpenBadUid);
    int denied = connect_app(10050);  // app comum nao e o launcher
    check("app-comum-nao-abre-1", open_code(denied, 10000) == kOpenDenied);
    close(denied);

    // 2. o spawnd aparece depois: o appsd conecta sozinho
    check("spawnd-escuta", spawnd_listen());
    check("appsd-reconecta-sozinho", spawnd_accept(3000));
    SpMsg m;
    check("open-gera-spawn", send_bg(a, bg(kBgOpen, 0, 10000)) && spawnd_recv(&m, 2000) && m.type == kSpSpawn && m.uid == 10000);
    BgMsg r;
    check("open-espera-o-resultado", recv_bg(a, &r, 200) == 0);
    SpMsg res = sp(kSpResult, 10000);
    res.code = kSpOk;
    spawnd_send(res);
    check("resultado-ok-responde-0", recv_bg(a, &r, 2000) == 1 && r.type == kBgOpenResult && r.uid == 10000 && r.code == kOpenOk);
    check("novo-processo-vai-ao-primeiro-plano", spawnd_recv(&m, 2000) && m.type == kSpSetState && m.uid == 10000 && m.state == kSpForeground);
    check("open-de-app-rodando-responde-na-hora", open_code(a, 10000) == kOpenOk);

    // 3. o proprio app fala de segundo plano
    int app = connect_app(10000);
    BgMsg b = bg(kBgBegin, kBgAudio, 0);
    check("bg-declarado-ok", send_bg(app, b) && recv_bg(app, &r, 2000) == 1 && r.type == kBgResult && r.kind == kBgAudio && r.code == kBgOk);
    b.kind = kBgTransfer;
    check("bg-nao-declarado-1", send_bg(app, b) && recv_bg(app, &r, 2000) == 1 && r.code == kBgNotDeclared);
    check("bg-de-uid-de-sistema-derruba", send_bg(a, bg(kBgBegin, kBgAudio, 0)) && recv_bg(a, &r, 2000) == -1);
    close(a);

    // 4. o app termina
    SpMsg ex = sp(kSpExited, 10000);
    ex.how = kSpExit;
    spawnd_send(ex);
    int a2 = connect_app(1000);
    check("open-depois-do-fim-pede-spawn-de-novo", send_bg(a2, bg(kBgOpen, 0, 10000)) && spawnd_recv(&m, 2000) && m.type == kSpSpawn && m.uid == 10000);

    // 5. o spawnd cai com o OPEN pendente
    close(g_sd);
    g_sd = -1;
    check("spawnd-caiu-open-pendente-falha", recv_bg(a2, &r, 2000) == 1 && r.type == kBgOpenResult && r.code == kOpenFailed);
    check("appsd-reconecta-de-novo", spawnd_accept(3000));
    check("depois-de-reconectar-funciona", send_bg(a2, bg(kBgOpen, 0, 10000)) && spawnd_recv(&m, 2000) && m.type == kSpSpawn);
    spawnd_send(sp(kSpResult, 10000));  // code 0
    check("responde", recv_bg(a2, &r, 2000) == 1 && r.code == kOpenOk);

    // 5b. quem pediu e foi embora sai da fila de espera (8 vagas por app)
    {
        int cs[8];
        bool ok = true;
        for (int i = 0; i < 8; i++) {
            cs[i] = connect_app(1000);
            ok = ok && cs[i] >= 0 && send_bg(cs[i], bg(kBgOpen, 0, 10001));
        }
        bool got = false;  // pula o SET_STATE que sobrou do app 10000
        while (ok && spawnd_recv(&m, 2000)) {
            if (m.type == kSpSpawn && m.uid == 10001) { got = true; break; }
            if (m.type != kSpSetState) break;
        }
        check("oito-esperando", ok && got);
        for (int i = 0; i < 8; i++) close(cs[i]);
        usleep(150000);
        int nine = connect_app(1000);
        check("o-nono-espera-em-vez-de-falhar", send_bg(nine, bg(kBgOpen, 0, 10001)) && recv_bg(nine, &r, 300) == 0);
        SpMsg ok1 = sp(kSpResult, 10001);
        spawnd_send(ok1);
        check("e-recebe-o-resultado", recv_bg(nine, &r, 2000) == 1 && r.type == kBgOpenResult && r.uid == 10001 && r.code == kOpenOk);
        close(nine);
    }

    // 5c. ocioso de verdade: com o spawnd ligado e ninguem falando, o laco nao acorda
    {
        char path[64];
        snprintf(path, sizeof path, "/proc/%ld/status", long(pid));
        auto wakeups = [&]() -> long {
            char b[4096];
            const int f = open(path, O_RDONLY);
            if (f < 0) return -1;
            const ssize_t n = read(f, b, sizeof b - 1);
            close(f);
            if (n <= 0) return -1;
            b[n] = 0;
            const char* at = strstr(b, "voluntary_ctxt_switches:");
            return at ? atol(at + 24) : -1;
        };
        const long w0 = wakeups();
        usleep(1500000);
        const long w1 = wakeups();
        check("ocioso-nao-acorda", w0 >= 0 && w1 >= 0 && w1 - w0 <= 3);
    }

    // 6. spawnd manda lixo: conexao cai e volta
    const uint8_t junk[3] = {7, 7, 7};
    (void)!send(g_sd, junk, sizeof junk, MSG_NOSIGNAL);
    close(g_sd);
    g_sd = -1;
    check("apos-lixo-reconecta", spawnd_accept(3000));

    // 7. log
    char buf[4096];
    const ssize_t n = read(lp[0], buf, sizeof buf - 1);
    buf[n > 0 ? n : 0] = 0;
    check("log-no-ar", n > 0 && strstr(buf, "appsd: no ar") != nullptr);
    check("log-spawnd-conectado", strstr(buf, "spawnd conectado") != nullptr);
    check("log-spawnd-desconectado", strstr(buf, "spawnd desconectado") != nullptr);

    // 8. parada
    close(a2);
    close(app);
    safe_kill(pid, SIGTERM);
    int code = -1;
    check("termina-com-sigterm", wait_exit(pid, &code, 3000) && code == 0);
    struct stat st;
    check("socket-removido", stat(g_sock.c_str(), &st) != 0);
    if (code == -1) safe_kill(pid, SIGKILL);
    close(g_sd);
    close(g_lis);
    g_sd = g_lis = -1;
    close(lp[0]);
    close(lp[1]);
}

// O appsd sobe com o spawnd ja tendo apps vivos: o spawnd manda um LIVE por app logo depois de
// aceitar a conexao, e o appsd adota o que esta instalado e manda matar o resto.
static void test_adopt() {
    int lp[2];
    (void)!pipe(lp);
    fcntl(lp[0], F_SETFL, O_NONBLOCK);
    check("adocao-spawnd-escuta", spawnd_listen());
    const pid_t pid = start_daemon(lp[1]);
    check("adocao-filho-subiu", pid > 1);
    check("adocao-conectou", spawnd_accept(3000));
    SpMsg live = sp(kSpLive, 10000);
    live.state = kSpForeground;
    spawnd_send(live);
    live = sp(kSpLive, 10001);
    live.state = kSpBackground;
    spawnd_send(live);
    live = sp(kSpLive, 10002);  // nao esta instalado
    live.state = kSpForeground;
    spawnd_send(live);
    SpMsg m;
    bool kill2 = false, other = false;
    for (int i = 0; i < 6 && spawnd_recv(&m, 600); i++) {
        if (m.type == kSpKill && m.uid == 10002) kill2 = true;
        else if (m.type != kSpSetState) other = true;  // so o SET_STATE da adocao e o KILL sao esperados
    }
    check("adocao-nao-instalado-leva-kill", kill2);
    check("adocao-nada-de-spawn-nem-kill-dos-instalados", !other);
    // OPEN do app adotado responde na hora, sem pedir processo novo
    int a = connect_app(1000);
    check("adocao-open-do-adotado-ok", a >= 0 && open_code(a, 10000) == kOpenOk);
    check("adocao-open-do-adotado-em-segundo-plano-ok", open_code(a, 10001) == kOpenOk);
    bool spawned = false;
    while (spawnd_recv(&m, 300)) spawned = spawned || m.type == kSpSpawn;
    check("adocao-open-nao-pediu-spawn", !spawned);
    check("adocao-open-do-nao-instalado-3", open_code(a, 10002) == kOpenNotInstalled);
    // o app adotado morre: o proximo OPEN pede processo novo
    SpMsg ex = sp(kSpExited, 10000);
    ex.how = kSpSignal;
    ex.value = 31;
    spawnd_send(ex);
    usleep(100000);
    check("adocao-depois-do-fim-pede-spawn", send_bg(a, bg(kBgOpen, 0, 10000)));
    bool asked = false;
    while (spawnd_recv(&m, 600)) {
        if (m.type == kSpSpawn && m.uid == 10000) { asked = true; break; }
    }
    check("adocao-depois-do-fim-pede-spawn-de-fato", asked);
    char buf[4096];
    const ssize_t n = read(lp[0], buf, sizeof buf - 1);
    buf[n > 0 ? n : 0] = 0;
    check("adocao-log-primeiro-plano", strstr(buf, "app 10000 adotado (primeiro plano)") != nullptr);
    check("adocao-log-segundo-plano", strstr(buf, "app 10001 adotado (segundo plano)") != nullptr);
    check("adocao-log-morto", strstr(buf, "app 10002 vivo mas nao instalado: morto") != nullptr);
    check("adocao-log-motivo-da-morte", strstr(buf, "app 10000 terminou: morto por SIGSYS") != nullptr);
    close(a);
    safe_kill(pid, SIGTERM);
    int code = -1;
    check("adocao-termina", wait_exit(pid, &code, 3000) && code == 0);
    if (code == -1) safe_kill(pid, SIGKILL);
    close(g_sd);
    close(g_lis);
    g_sd = g_lis = -1;
    close(lp[0]);
    close(lp[1]);
}

static void test_bad_socket() {
    const pid_t pid = fork();
    if (pid == 0) {
        DaemonConfig cfg;
        cfg.root = g_root.c_str();
        cfg.socket_path = "/naoexiste/pasta/appsd";
        cfg.spawnd_path = g_spawnd.c_str();
        cfg.log_fd = open("/dev/null", O_WRONLY);
        _exit(daemon_run(cfg, &g_stop));
    }
    int code = -1;
    check("socket-recusado-sai-com-1", wait_exit(pid, &code, 3000) && code == 1);
}

static void test_binary(const char* bin) {
    int code = -1;
    pid_t p = fork();
    if (p == 0) {
        const int nul = open("/dev/null", O_WRONLY);
        dup2(nul, 2);
        execl(bin, bin, (char*)nullptr);
        _exit(127);
    }
    check("binario-sem-args-sai-com-2", wait_exit(p, &code, 3000) && code == 2);

    for (int sig : {SIGTERM, SIGINT}) {
        p = fork();
        if (p == 0) {
            const int nul = open("/dev/null", O_WRONLY);
            dup2(nul, 2);
            sigset_t inh;  // como sob o init: os sinais de parada ja chegam bloqueados
            sigemptyset(&inh);
            sigaddset(&inh, SIGTERM);
            sigaddset(&inh, SIGINT);
            sigprocmask(SIG_BLOCK, &inh, nullptr);
            execl(bin, bin, g_root.c_str(), g_sock.c_str(), g_spawnd.c_str(), (char*)nullptr);
            _exit(127);
        }
        struct stat st;
        const int64_t end = now_ms() + 3000;
        while (stat(g_sock.c_str(), &st) != 0 && now_ms() < end) usleep(5000);
        check(sig == SIGTERM ? "binario-cria-o-socket-0666" : "binario-sobe-de-novo", stat(g_sock.c_str(), &st) == 0 && S_ISSOCK(st.st_mode) && (st.st_mode & 0777) == 0666);
        safe_kill(p, sig);
        check(sig == SIGTERM ? "binario-para-com-sigterm" : "binario-para-com-sigint", wait_exit(p, &code, 3000) && code == 0);
        check(sig == SIGTERM ? "binario-remove-o-socket" : "binario-remove-o-socket-de-novo", stat(g_sock.c_str(), &st) != 0);
        if (!wait_exit(p, &code, 1)) safe_kill(p, SIGKILL);
    }
}

int main(int, char** argv) {
    // o binario appsd fica na mesma pasta do teste
    std::string bin = argv[0];
    const size_t slash = bin.rfind('/');
    bin = slash == std::string::npos ? "appsd" : bin.substr(0, slash + 1) + "appsd";
    signal(SIGPIPE, SIG_IGN);
    g_uid = (volatile uint32_t*)mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (g_uid == (volatile uint32_t*)MAP_FAILED) { check("mmap", false); return 1; }
    char r[256];
    if (!fx_new_root(r, sizeof r)) { check("raiz-temporaria", false); return 1; }
    g_root = r;
    g_dir = r;
    g_sock = g_dir + "/appsd.sock";
    g_spawnd = g_dir + "/spawnd.sock";
    check("monta-registro", fx_add_app(r, "br.t.musica", 10000, "background.audio\n") && fx_add_app(r, "br.t.outro", 10001, ""));

    test_args();
    test_flow();
    test_adopt();
    test_bad_socket();
    test_binary(bin.c_str());
    fx_rm_rf(r);
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
