// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// daemon.h e o binario spawnd. O laco roda de verdade (socket, fork, exec), com o cgroup
// numa pasta comum onde o falso imita o kernel: o filho se anota em cgroup.procs e o kill
// mata quem esta la. No fim, o binario spawnd inteiro e subido e parado.
#include "daemon.h"

#include "child_real.h"
#include "registry.h"  // sdk/app/lib

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <sys/time.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const char* kKey = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";

static int rm_cb(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }
static void rm_rf(const char* p) { (void)nftw(p, rm_cb, 16, FTW_DEPTH | FTW_PHYS); }
static bool exists(const std::string& p) {
    struct stat st;
    return lstat(p.c_str(), &st) == 0;
}
static int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}
static int open_fds() {
    int n = 0;
    for (int fd = 0; fd < 256; fd++)
        if (fcntl(fd, F_GETFD) != -1) n++;
    return n;
}
// Nunca kill(-1) nem kill(0): um pid ruim derrubaria a maquina.
static void safe_kill(pid_t pid, int sig) {
    if (pid > 1) ::kill(pid, sig);
}
static bool dead(pid_t pid) { return pid > 1 && ::kill(pid, 0) != 0 && errno == ESRCH; }
template <class F> static bool wait_for(F f, int ms) {
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        if (f()) return true;
        usleep(5000);
    }
    return f();
}
static std::string slurp(const std::string& path) {
    std::string out;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return out;
    char b[128];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
    fclose(f);
    return out;
}
static bool put(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    const bool ok = fputs(text, f) >= 0;
    return fclose(f) == 0 && ok;
}

static bool add_app(const char* root, const char* id, uint32_t uid) {
    AppRecord rec;
    memset(&rec, 0, sizeof rec);
    rec.uid = uid;
    rec.version[0] = 1;
    memcpy(rec.key_hex, kKey, 65);
    rec.state = AppState::Installed;
    if (reg_write_app(root, id, rec) != RegError::Ok) return false;
    char text[600];
    snprintf(text, sizeof text,
             "format = 1\nid = \"%s\"\nname = \"Calculator\"\nversion = \"1.0.0\"\narchitecture = \"aarch64\"\n"
             "type = \"app\"\napi_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"bin/calc\"\nlicense = \"MIT\"\n",
             id);
    return reg_write_manifest(root, id, (const uint8_t*)text, strlen(text)) == RegError::Ok;
}

// Imita o cgroup: pasta comum; o filho se anota em cgroup.procs; kill mata quem esta la.
struct FakeCg : CgroupDriver {
    int busy = 0;  // -1 = o remove diz EBUSY sempre
    int create(const char* dir, const AppLimits&) override { return mkdir(dir, 0755) == 0 ? 0 : errno; }
    int kill(const char* dir) override {
        const std::string s = slurp(std::string(dir) + "/cgroup.procs");
        const char* p = s.c_str();
        while (*p) {
            char* end = nullptr;
            const long v = strtol(p, &end, 10);
            if (end == p) break;
            safe_kill(pid_t(v), SIGKILL);
            p = end;
        }
        return 0;
    }
    int remove(const char* dir) override {
        if (busy != 0) return EBUSY;
        unlink((std::string(dir) + "/cgroup.procs").c_str());
        return rmdir(dir) == 0 ? 0 : errno;
    }
    int set_state(const char*, uint64_t, uint32_t) override { return 0; }
};

// Passos de mentira; no exec este teste vira o app. O app muda pelo id no caminho.
struct FakeOps : ChildOps {
    int join_cgroup(const char* dir) override {
        const std::string f = std::string(dir) + "/cgroup.procs";
        const int fd = open(f.c_str(), O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
        if (fd < 0) return errno;
        char b[24];
        const int n = snprintf(b, sizeof b, "%d\n", int(getpid()));
        const ssize_t w = write(fd, b, size_t(n));
        close(fd);
        return w == n ? 0 : EIO;
    }
    int drop_groups() override { return 0; }
    int set_gid(uint32_t) override { return 0; }
    int set_uid(uint32_t) override { return 0; }
    int drop_caps() override { return 0; }
    int no_new_privs() override { return 0; }
    int close_fds(int) override { return 0; }
    int stdio_null() override { return 0; }
    int change_dir(const char*) override { return 0; }
    int landlock(const LaunchPlan&) override { return 0; }
    int seccomp() override { return 0; }
    int exec(const char* path, char* const[], char* const[]) override {
        char* const av[] = {const_cast<char*>(strstr(path, "br.exemplo.sai") ? "app-sai" : "app-dorme"), nullptr};
        execv("/proc/self/exe", av);
        return errno;
    }
};

static volatile sig_atomic_t g_stop = 0;
static void on_term(int) { g_stop = 1; }
static bool uid_fn_1002(int, void*, uint32_t* uid) {
    *uid = 1002;
    return true;
}

static int connect_to(const std::string& path) {
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", path.c_str());
    if (connect(fd, (struct sockaddr*)&sa, sizeof sa) != 0) {
        close(fd);
        return -1;
    }
    struct timeval tv = {3, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    return fd;
}
static bool send_msg(int fd, uint32_t type, uint32_t uid) {
    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.uid = uid;
    uint8_t b[kSpMaxSize];
    size_t n = 0;
    return sp_encode(m, SpDir::ToServer, b, sizeof b, &n) && send(fd, b, n, 0) == ssize_t(n);
}
static bool recv_msg(int fd, SpMsg* m) {
    uint8_t b[kSpMaxSize];
    const ssize_t n = recv(fd, b, sizeof b, 0);
    return n > 0 && sp_decode(b, size_t(n), 0, SpDir::ToClient, m) == SpDecodeError::Ok;
}
// Trocas de contexto voluntarias do processo: cada acordar do laco conta uma.
static long wakeups(pid_t pid) {
    const std::string t = slurp("/proc/" + std::to_string(long(pid)) + "/status");
    const size_t at = t.find("voluntary_ctxt_switches:");
    return at == std::string::npos ? -1 : atol(t.c_str() + at + 24);
}
static long read_pid(const std::string& f) { return atol(slurp(f).c_str()); }

int main(int argc, char** argv) {
    if (argc == 1 && strcmp(argv[0], "app-dorme") == 0) {
        const char* f = getenv("FSO_PIDFILE");
        if (f) {
            FILE* o = fopen(f, "w");
            if (o) {
                fprintf(o, "%d\n", int(getpid()));
                fclose(o);
            }
        }
        alarm(30);
        for (;;) pause();
    }
    if (argc == 1 && strcmp(argv[0], "app-sai") == 0) return 7;

    alarm(150);
    char tpl[256];
    const char* td = getenv("TMPDIR");
    snprintf(tpl, sizeof tpl, "%s/fso-daemon-XXXXXX", td && *td ? td : "/tmp");
    char* tmp = mkdtemp(tpl);
    check("tmpdir", tmp != nullptr);
    if (!tmp) return 1;
    chmod(tmp, 0755);
    const std::string T = tmp;
    const std::string CG = T + "/cg", SOCK = T + "/spawnd.sock", MI = T + "/meminfo", PIDF = T + "/pid";
    check("preparo", reg_init(tmp) == RegError::Ok && mkdir(CG.c_str(), 0755) == 0 &&
                         put(MI, "MemTotal:       8192000 kB\n") && add_app(tmp, "br.exemplo.um", 10000) &&
                         add_app(tmp, "br.exemplo.sai", 10001));
    setenv("FSO_PIDFILE", PIDF.c_str(), 1);

    // argumentos
    {
        DaemonConfig c;
        char a0[] = "spawnd", a1[] = "/", a2[] = "/cg", a3[] = "/s", e[] = "";
        char* ok[] = {a0, a1, a2, a3};
        char* few[] = {a0, a1, a2};
        char* many[] = {a0, a1, a2, a3, a0};
        char* vazio[] = {a0, a1, e, a3};
        check("args-certos", daemon_parse_args(4, ok, &c) && strcmp(c.root, "/") == 0 && strcmp(c.cgroup_base, "/cg") == 0 &&
                                 strcmp(c.socket_path, "/s") == 0);
        check("args-de-menos-e-de-mais", !daemon_parse_args(3, few, &c) && !daemon_parse_args(5, many, &c) &&
                                             !daemon_parse_args(1, ok, &c) && !daemon_parse_args(0, ok, &c));
        check("args-vazio-e-nulo", !daemon_parse_args(4, vazio, &c) && !daemon_parse_args(4, nullptr, &c) &&
                                       !daemon_parse_args(4, ok, nullptr));
        check("config-padrao", c.poll_ms == -1 && c.appsd_uid == kSpDefaultAppsdUid && strcmp(c.meminfo, "/proc/meminfo") == 0);
    }

    const int fds0 = open_fds();
    FakeCg cg;
    FakeOps ops;
    volatile sig_atomic_t stop_now = 1;  // o laco nem roda: so a subida e a parada
    auto cfg = [&] {
        DaemonConfig c;
        c.root = tmp;
        c.cgroup_base = CG.c_str();
        c.socket_path = SOCK.c_str();
        c.meminfo = MI.c_str();
        c.uid_fn = uid_fn_1002;
        return c;
    };

    // subida recusada
    {
        DaemonConfig c = cfg();
        c.meminfo = "/nao/existe";
        check("sobe-sem-meminfo-recusa", daemon_run(c, &cg, &ops, &stop_now) == 1 && !exists(SOCK));
        const std::string tiny = T + "/mi-pequeno", lixo = T + "/mi-lixo";
        put(tiny, "MemTotal: 1024 kB\n");
        put(lixo, "nada\n");
        c = cfg();
        c.meminfo = tiny.c_str();
        check("sobe-memtotal-pequeno-recusa", daemon_run(c, &cg, &ops, &stop_now) == 1);
        c.meminfo = lixo.c_str();
        check("sobe-meminfo-lixo-recusa", daemon_run(c, &cg, &ops, &stop_now) == 1);
        c = cfg();
        c.root = "relativo";
        check("sobe-root-ruim-recusa", daemon_run(c, &cg, &ops, &stop_now) == 1);
        c = cfg();
        c.cgroup_base = "/";
        check("sobe-cgroup-base-barra-recusa", daemon_run(c, &cg, &ops, &stop_now) == 1);
        c.cgroup_base = "cg/relativo";
        check("sobe-cgroup-base-relativa-recusa", daemon_run(c, &cg, &ops, &stop_now) == 1);
        c = cfg();
        const std::string nodir = T + "/nao-existe/s.sock";
        c.socket_path = nodir.c_str();
        check("sobe-socket-recusado", daemon_run(c, &cg, &ops, &stop_now) == 1);
        c = cfg();
        c.socket_path = nullptr;
        check("sobe-config-incompleta", daemon_run(c, &cg, &ops, &stop_now) == 1 &&
                                            daemon_run(cfg(), nullptr, &ops, &stop_now) == 1 &&
                                            daemon_run(cfg(), &cg, nullptr, &stop_now) == 1 &&
                                            daemon_run(cfg(), &cg, &ops, nullptr) == 1);
        check("recusas-sem-fd-sobrando", open_fds() == fds0);
    }

    // subida e parada sem apps; pasta velha limpa, o resto intocado
    {
        mkdir((CG + "/app-10005").c_str(), 0755);
        mkdir((CG + "/outro").c_str(), 0755);
        mkdir((CG + "/app-abc").c_str(), 0755);
        const pid_t old = fork();
        if (old == 0) {
            alarm(20);
            for (;;) pause();
        }
        mkdir((CG + "/app-10006").c_str(), 0755);
        put(CG + "/app-10006/cgroup.procs", (std::to_string(old) + "\n").c_str());
        DaemonConfig c = cfg();
        check("sobe-e-para-0", daemon_run(c, &cg, &ops, &stop_now) == 0);
        check("pasta-velha-removida", !exists(CG + "/app-10005") && !exists(CG + "/app-10006"));
        check("pasta-de-outro-nome-intocada", exists(CG + "/outro") && exists(CG + "/app-abc"));
        int st = 0;
        check("processo-velho-morto-pelo-cgroup-kill",
              waitpid(old, &st, 0) == old && WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);
        check("socket-some-na-parada", !exists(SOCK));
        rmdir((CG + "/outro").c_str());
        rmdir((CG + "/app-abc").c_str());

        // pasta teimosa: sobe assim mesmo
        mkdir((CG + "/app-10007").c_str(), 0755);
        FakeCg teimoso;
        teimoso.busy = -1;
        c.sweep_timeout_ms = 50;
        const int64_t t0 = now_ms();
        check("pasta-teimosa-sobe-assim-mesmo", daemon_run(c, &teimoso, &ops, &stop_now) == 0 && exists(CG + "/app-10007"));
        check("pasta-teimosa-espera-o-prazo", now_ms() - t0 >= 50);
        rmdir((CG + "/app-10007").c_str());

        // base que nao existe: avisa e sobe
        const std::string nobase = T + "/sem-base";
        c = cfg();
        c.cgroup_base = nobase.c_str();
        check("base-inexistente-sobe", daemon_run(c, &cg, &ops, &stop_now) == 0);
        check("sem-fd-sobrando", open_fds() == fds0);
    }

    // varredura: so o nome certo, e conta o que ficou
    {
        const std::string B = T + "/sw";
        mkdir(B.c_str(), 0755);
        const char* dirs[] = {"app-10000", "app-19999", "app-10001", "app-9999", "app-20000", "app-010000",
                              "app-100000", "app-1000a", "app-", "app", "other-10001", "app-10000x", "app--10000"};
        for (const char* d : dirs) mkdir((B + "/" + d).c_str(), 0755);
        put(B + "/app-10002", "arquivo com nome de app");
        FakeCg c;
        SweepResult r;
        check("varre-ok", sweep_stale_cgroups(B.c_str(), c, 100, &r));
        check("varre-achou-4-removeu-3-ficou-1", r.found == 4 && r.removed == 3 && r.failed == 1);
        check("varre-removeu-os-de-nome-certo", !exists(B + "/app-10000") && !exists(B + "/app-19999") && !exists(B + "/app-10001"));
        check("varre-nao-mexe-nos-outros", exists(B + "/app-9999") && exists(B + "/app-20000") && exists(B + "/app-010000") &&
                                                exists(B + "/app-100000") && exists(B + "/app-1000a") && exists(B + "/app-") &&
                                                exists(B + "/app") && exists(B + "/other-10001") && exists(B + "/app-10000x") &&
                                                exists(B + "/app--10000"));
        check("varre-arquivo-fica", exists(B + "/app-10002"));
        check("varre-base-ruim", !sweep_stale_cgroups("/", c, 0, &r) && r.found == 0 && !sweep_stale_cgroups("rel", c, 0, &r) &&
                                     !sweep_stale_cgroups(nullptr, c, 0, &r) &&
                                     !sweep_stale_cgroups((T + "/nao-existe").c_str(), c, 0, &r));
        mkdir((B + "/app-10003").c_str(), 0755);
        FakeCg busy;
        busy.busy = -1;
        check("varre-teimosa", sweep_stale_cgroups(B.c_str(), busy, 30, &r) && r.found == 2 && r.removed == 0 && r.failed == 2);  // app-10003 e o arquivo app-10002 de antes
        rm_rf(B.c_str());
    }

    // o laco inteiro, num processo filho: SPAWN, EXITED, KILL, SIGTERM
    {
        mkdir((CG + "/app-10001").c_str(), 0755);  // sobra de antes: sera limpa ao subir
        fflush(stdout);
        const pid_t d = fork();
        if (d == 0) {
            struct sigaction sa;
            memset(&sa, 0, sizeof sa);
            sa.sa_handler = on_term;
            sigaction(SIGTERM, &sa, nullptr);
            {  // como sob o init: SIGCHLD e os de parada ja chegam bloqueados
                sigset_t inh;
                sigemptyset(&inh);
                sigaddset(&inh, SIGCHLD);
                sigaddset(&inh, SIGTERM);
                sigaddset(&inh, SIGINT);
                sigprocmask(SIG_BLOCK, &inh, nullptr);
            }
            DaemonConfig c = cfg();
            FakeCg cg2;
            FakeOps ops2;
            _exit(daemon_run(c, &cg2, &ops2, &g_stop));
        }
        int fd = -1;
        check("laco-socket-aparece", wait_for([&] { return (fd = connect_to(SOCK)) >= 0; }, 5000));
        check("laco-limpou-a-pasta-velha-ao-subir", wait_for([&] { return !exists(CG + "/app-10001"); }, 3000));
        SpMsg r;
        check("laco-spawn-nao-instalado-2", send_msg(fd, kSpSpawn, 10009) && recv_msg(fd, &r) && r.type == kSpResult && r.code == kSpNotInstalled);
        check("laco-spawn-uid-ruim-1", send_msg(fd, kSpSpawn, 5) && recv_msg(fd, &r) && r.code == kSpBadUid);
        check("laco-spawn-ok", send_msg(fd, kSpSpawn, 10000) && recv_msg(fd, &r) && r.code == kSpOk);
        pid_t app = 0;
        check("laco-app-vivo", wait_for([&] { return (app = pid_t(read_pid(PIDF))) > 1; }, 3000) && !dead(app));
        check("laco-spawn-ja-rodando-4", send_msg(fd, kSpSpawn, 10000) && recv_msg(fd, &r) && r.code == kSpRunning);
        check("laco-app-que-sai-spawn", send_msg(fd, kSpSpawn, 10001) && recv_msg(fd, &r) && r.code == kSpOk);
        check("laco-exited-saida-7", recv_msg(fd, &r) && r.type == kSpExited && r.uid == 10001 && r.how == kSpExit && r.value == 7);
        check("laco-cgroup-removido-antes-do-exited", !exists(CG + "/app-10001"));
        {  // corrida: app que morre logo apos o spawn; nenhum aviso pode se perder (sem timer, ficaria mudo)
            struct timeval tv = {3, 0};  // se um aviso se perder, falha em vez de travar
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            int got = 0;
            for (int i = 0; i < 150; i++) {
                SpMsg q;
                if (!send_msg(fd, kSpSpawn, 10001) || !recv_msg(fd, &q) || q.type != kSpResult || q.code != kSpOk) break;
                if (!recv_msg(fd, &q) || q.type != kSpExited || q.uid != 10001) break;
                got++;
            }
            tv.tv_sec = 0;
            setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
            check("laco-150-fins-de-app-sem-perder-nenhum", got == 150);
        }
        check("laco-kill", send_msg(fd, kSpKill, 10000) && recv_msg(fd, &r) && r.type == kSpExited && r.uid == 10000 &&
                               r.how == kSpSignal && r.value == SIGKILL);
        check("laco-app-morto-pelo-kill", wait_for([&] { return dead(app); }, 3000) && !exists(CG + "/app-10000"));
        unlink(PIDF.c_str());
        check("laco-spawn-de-novo", send_msg(fd, kSpSpawn, 10000) && recv_msg(fd, &r) && r.code == kSpOk);
        check("laco-app-novo-vivo", wait_for([&] { return (app = pid_t(read_pid(PIDF))) > 1; }, 3000) && !dead(app));

        {  // ocioso de verdade: sem pedido e sem app terminando, o laco nao acorda (antes: 10 por segundo)
            const long w0 = wakeups(d);
            usleep(1500000);
            const long w1 = wakeups(d);
            check("laco-ocioso-nao-acorda", w0 >= 0 && w1 >= 0 && w1 - w0 <= 3);
        }
        kill(d, SIGTERM);
        int st = 0;
        check("laco-sigterm-sai-com-0", wait_for([&] { return waitpid(d, &st, WNOHANG) == d; }, 6000) && WIFEXITED(st) &&
                                            WEXITSTATUS(st) == 0);
        check("laco-parada-matou-o-app", dead(app));
        check("laco-parada-removeu-cgroup-e-socket", !exists(CG + "/app-10000") && !exists(SOCK));
        check("laco-parada-avisou-o-appsd", recv_msg(fd, &r) && r.type == kSpExited && r.uid == 10000 && r.how == kSpSignal);
        close(fd);
    }

    // parada com app que nao morre: espera o prazo, avisa, sai com 0 e deixa o app
    {
        struct NoKillCg : FakeCg {
            int kill(const char*) override { return 0; }  // o cgroup.kill "nao funcionou"
        };
        unlink(PIDF.c_str());
        fflush(stdout);
        const pid_t d = fork();
        if (d == 0) {
            struct sigaction sa;
            memset(&sa, 0, sizeof sa);
            sa.sa_handler = on_term;
            sigaction(SIGTERM, &sa, nullptr);
            g_stop = 0;
            DaemonConfig c = cfg();
            c.poll_ms = 20;
            c.stop_timeout_ms = 300;
            NoKillCg cg3;
            FakeOps ops3;
            _exit(daemon_run(c, &cg3, &ops3, &g_stop));
        }
        int fd = -1;
        check("teimoso-socket-aparece", wait_for([&] { return (fd = connect_to(SOCK)) >= 0; }, 5000));
        SpMsg r;
        check("teimoso-spawn-ok", fd >= 0 && send_msg(fd, kSpSpawn, 10000) && recv_msg(fd, &r) && r.code == kSpOk);
        pid_t app = 0;
        check("teimoso-app-vivo", wait_for([&] { return (app = pid_t(read_pid(PIDF))) > 1; }, 3000));
        const int64_t t0 = now_ms();
        kill(d, SIGTERM);
        int st = 0;
        check("teimoso-sai-com-0", wait_for([&] { return waitpid(d, &st, WNOHANG) == d; }, 6000) && WIFEXITED(st) &&
                                       WEXITSTATUS(st) == 0);
        const int64_t dt = now_ms() - t0;
        check("teimoso-esperou-o-prazo-e-nao-mais", dt >= 300 && dt < 3000);
        check("teimoso-app-ficou-vivo", !dead(app));
        safe_kill(app, SIGKILL);
        if (fd >= 0) close(fd);
        rm_rf((CG + "/app-10000").c_str());
        unlink(SOCK.c_str());
    }

    // o binario spawnd de verdade
    {
        char self[512];
        const ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
        std::string bin = n > 0 ? std::string(self, size_t(n)) : "";
        bin = bin.substr(0, bin.rfind('/') + 1) + "spawnd";
        check("binario-existe", exists(bin));
        auto run = [&](const char* a1, const char* a2, const char* a3) -> pid_t {
            fflush(stdout);
            const pid_t p = fork();
            if (p == 0) {
                const int nul = open("/dev/null", O_WRONLY);
                if (nul >= 0) dup2(nul, 2);
                if (a1) execl(bin.c_str(), "spawnd", a1, a2, a3, (char*)nullptr);
                execl(bin.c_str(), "spawnd", (char*)nullptr);
                _exit(99);
            }
            return p;
        };
        int st = 0;
        pid_t p = run(nullptr, nullptr, nullptr);
        check("binario-sem-argumentos-2", waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 2);
        const std::string rs = T + "/real.sock", cg2 = T + "/cg2";
        mkdir(cg2.c_str(), 0755);
        p = run(tmp, "relativo", rs.c_str());
        check("binario-base-ruim-1", waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 1);
        uint64_t mt = 0;
        if (!read_mem_total("/proc/meminfo", &mt)) {
            printf("pulado: binario spawnd subir de verdade (sem /proc/meminfo legivel)\n");
        } else {
            p = run(tmp, cg2.c_str(), rs.c_str());
            int fd = -1;
            check("binario-sobe-e-abre-o-socket", wait_for([&] { return (fd = connect_to(rs)) >= 0; }, 5000));
            if (fd >= 0) close(fd);
            safe_kill(p, SIGTERM);
            check("binario-sigterm-sai-com-0", wait_for([&] { return waitpid(p, &st, WNOHANG) == p; }, 5000) &&
                                                   WIFEXITED(st) && WEXITSTATUS(st) == 0);
            if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0)) safe_kill(p, SIGKILL);
            check("binario-apagou-o-socket", !exists(rs));
        }
    }

    check("fim-sem-fd-sobrando", open_fds() == fds0);
    rm_rf(tmp);
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
