// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// spawn_app (spawnapp.h). O fork, o cano e o exec sao de verdade; o cgroup e uma pasta
// comum e os passos do filho sao um falso, que no exec roda este proprio teste como
// app. Como root rodam tambem as operacoes e o cgroup reais.
#include "spawnapp.h"

#include "cgroup.h"
#include "child_real.h"
#include "msg.h"

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <linux/capability.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const uint32_t kAppUid = 10042;

static bool exists(const std::string& p) {
    struct stat st;
    return lstat(p.c_str(), &st) == 0;
}
static int rm_cb(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }
static void rm_rf(const char* p) { nftw(p, rm_cb, 16, FTW_DEPTH | FTW_PHYS); }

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
static bool no_children() { return waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD; }

// Pasta comum no lugar do cgroup; anota as chamadas em log (c, k, r).
struct FakeCg : CgroupDriver {
    std::string log;
    int create_err = 0;   // erro forcado no create
    int second_err = 0;   // erro forcado do segundo create em diante
    int busy = 0;         // quantas vezes o remove ainda diz EBUSY (-1 = sempre)
    int kill_err = 0;
    int creates = 0;
    AppLimits seen{};
    int create(const char* dir, const AppLimits& l) override {
        log += 'c';
        seen = l;
        creates++;
        if (create_err) return create_err;
        if (creates > 1 && second_err) return second_err;
        return mkdir(dir, 0755) == 0 ? 0 : errno;
    }
    int kill(const char*) override {
        log += 'k';
        return kill_err;
    }
    int remove(const char* dir) override {
        log += 'r';
        if (busy != 0) {
            if (busy > 0) busy--;
            return EBUSY;
        }
        return rmdir(dir) == 0 ? 0 : errno;
    }
    int set_state(const char*, uint64_t, uint32_t) override { return 0; }
    int count(char c) const {
        int n = 0;
        for (char x : log) n += x == c;
        return n;
    }
};

// Passos de mentira: falha ou trava no passo pedido; no exec, este teste vira o app.
struct FakeOps : ChildOps {
    int fail_step = 0, fail_err = EPERM, hang_step = 0;
    uint32_t switch_uid = 0;  // troca de uid de verdade antes de travar (so root)
    const char* app = "app-dorme";
    bool check_signals = false;  // no filho: mascara = a original e nada ignorado (senao o passo falha)
    sigset_t want;               // a mascara original (o Android ja traz o sinal 32 bloqueado)
    bool signals_clean() const {
        sigset_t cur;
        if (sigprocmask(SIG_BLOCK, nullptr, &cur) != 0) return dirty("sigprocmask falhou", 0);
        for (int sig = 1; sig < NSIG; sig++) {
            if (sig == SIGKILL || sig == SIGSTOP) continue;
            if (sigismember(&cur, sig) != sigismember(&want, sig)) return dirty("mascara diferente da original:", sig);
            struct sigaction sa;
            if (sigaction(sig, nullptr, &sa) == 0 && !(sa.sa_flags & SA_SIGINFO) && sa.sa_handler == SIG_IGN) return dirty("ignorado", sig);
        }
        return true;
    }
    // Diz no stderr do filho o que sobrou (o filho so devolve EINVAL ao pai).
    static bool dirty(const char* what, int sig) {
        char l[80];
        const int n = snprintf(l, sizeof l, "FILHO-SINAL: %s %d\n", what, sig);
        if (n > 0) (void)!write(2, l, size_t(n));
        return false;
    }
    int at(ChildStep s) {
        if (check_signals && s == ChildStep::ChangeDir && !signals_clean()) return EINVAL;
        if (hang_step == int(s)) {
            if (switch_uid && setresuid(switch_uid, switch_uid, switch_uid) != 0) return errno;
            alarm(10);  // se ninguem matar, nao fica para sempre
            for (;;) pause();
        }
        return fail_step == int(s) ? fail_err : 0;
    }
    int join_cgroup(const char*) override { return at(ChildStep::JoinCgroup); }
    int drop_groups() override { return at(ChildStep::DropGroups); }
    int set_gid(uint32_t) override { return at(ChildStep::SetGid); }
    int set_uid(uint32_t) override { return at(ChildStep::SetUid); }
    int drop_caps() override { return at(ChildStep::DropCaps); }
    int no_new_privs() override { return at(ChildStep::NoNewPrivs); }
    int close_fds(int) override { return at(ChildStep::CloseFds); }
    int stdio_null() override { return at(ChildStep::StdioNull); }
    int change_dir(const char*) override { return at(ChildStep::ChangeDir); }
    int landlock(const LaunchPlan&) override { return at(ChildStep::Landlock); }
    int seccomp() override { return at(ChildStep::Seccomp); }
    int exec(const char*, char* const[], char* const[]) override {
        const int e = at(ChildStep::Exec);
        if (e) return e;
        char* const av[] = {const_cast<char*>(app), nullptr};
        execv("/proc/self/exe", av);
        return errno;
    }
};

static LaunchPlan make_plan(const std::string& root, const std::string& cgbase) {
    LaunchIn in;
    in.root = root.c_str();
    in.cgroup_base = cgbase.c_str();
    in.id = "br.exemplo.selftest";
    in.uid = kAppUid;
    in.executable = "bin/calc";
    in.mem_total = uint64_t(8192) << 20;
    LaunchPlan p;
    if (launch_plan(in, &p) != LaunchError::Ok) abort();
    return p;
}

static bool is_failure(const SpawnOutcome& o, SpawnWhy why) { return o.code == kSpFailed && o.pid == -1 && o.why == why; }

// O app dorme: confere que esta vivo, mata e recolhe.
static bool alive_then_stop(pid_t pid) {
    if (pid <= 0 || waitpid(pid, nullptr, WNOHANG) != 0) return false;
    kill(pid, SIGKILL);
    return waitpid(pid, nullptr, 0) == pid;
}

static bool copy_self(const std::string& to) {
    const int in = open("/proc/self/exe", O_RDONLY), out = open(to.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0755);
    char b[65536];
    ssize_t n = -1;
    if (in >= 0 && out >= 0)
        while ((n = read(in, b, sizeof b)) > 0 && write(out, b, size_t(n)) == n) {}
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    return n == 0;
}

int main(int argc, char** argv) {
    if (argc == 1 && strcmp(argv[0], "app-dorme") == 0) {
        alarm(30);
        for (;;) pause();
    }
    if (argc == 1 && strcmp(argv[0], "app-sai") == 0) return 7;
    // o app da cadeia real: executado pelo caminho instalado, com o uid dele
    if (argc == 1 && strstr(argv[0], "/apps/br.exemplo.selftest/current/bin/calc"))
        _exit(getuid() == kAppUid ? 0 : 11);  // sem atexit: o LeakSanitizer usaria ptrace, que o filtro mata

    umask(0);
    alarm(120);
    char tpl[256];
    const char* td = getenv("TMPDIR");
    snprintf(tpl, sizeof tpl, "%s/fso-spawn-XXXXXX", td && *td ? td : "/tmp");
    char* tmp = mkdtemp(tpl);
    check("tmpdir", tmp != nullptr);
    if (!tmp) return 1;
    chmod(tmp, 0755);
    const std::string T = tmp;
    const LaunchPlan plan = make_plan(T, T);
    const std::string dir = plan.cgroup;
    const int fds0 = open_fds();

    {  // sucesso
        FakeCg cg;
        FakeOps ops;
        SpawnEnv env{&cg, &ops};
        check("prazos-padrao", env.stale_timeout_ms == 2000 && env.exec_timeout_ms == 5000);
        const SpawnOutcome o = spawn_app(env, plan);
        check("sucesso-codigo-0", o.code == kSpOk && o.why == SpawnWhy::Ok && o.err == 0);
        check("sucesso-so-criou-o-cgroup", cg.log == "c" && exists(dir));
        check("sucesso-limites-do-plano", cg.seen.mem_max == plan.limits.mem_max && cg.seen.mem_high == plan.limits.mem_high);
        check("sucesso-app-vivo", alive_then_stop(o.pid));
        check("sucesso-sem-fd-sobrando", open_fds() == fds0);
        rmdir(dir.c_str());
    }
    {  // o spawnd bloqueia e ignora sinais; o filho entra no exec com tudo limpo
        sigset_t blk, old;
        sigemptyset(&blk);
        sigaddset(&blk, SIGCHLD);
        sigaddset(&blk, SIGTERM);
        sigaddset(&blk, SIGUSR1);
        sigprocmask(SIG_BLOCK, &blk, &old);
        struct sigaction ign, oldpipe, oldusr2;
        memset(&ign, 0, sizeof ign);
        ign.sa_handler = SIG_IGN;
        sigaction(SIGPIPE, &ign, &oldpipe);
        sigaction(SIGUSR2, &ign, &oldusr2);
        FakeCg cg;
        FakeOps ops;
        ops.check_signals = true;
        ops.want = old;
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, plan);
        check("filho-sem-sinais-bloqueados-nem-ignorados", o.code == kSpOk && o.why == SpawnWhy::Ok);
        check("filho-o-spawnd-continua-com-os-dele", sigaction(SIGPIPE, nullptr, &ign) == 0 && ign.sa_handler == SIG_IGN &&
                                                         sigismember(&old, SIGTERM) == 0 && ({ sigset_t c; sigprocmask(SIG_BLOCK, nullptr, &c); sigismember(&c, SIGTERM) == 1; }));
        alive_then_stop(o.pid);
        sigaction(SIGPIPE, &oldpipe, nullptr);
        sigaction(SIGUSR2, &oldusr2, nullptr);
        sigprocmask(SIG_SETMASK, &old, nullptr);
        rmdir(dir.c_str());
    }
    {  // app que sai na hora: o exec aconteceu, entao e sucesso e quem chama recolhe
        FakeCg cg;
        FakeOps ops;
        ops.app = "app-sai";
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, plan);
        int st = 0;
        check("sai-na-hora-ok", o.code == kSpOk && o.pid > 0);
        check("sai-na-hora-status-fica-para-quem-chama",
              o.pid > 0 && waitpid(o.pid, &st, 0) == o.pid && WIFEXITED(st) && WEXITSTATUS(st) == 7);
        rmdir(dir.c_str());
    }
    for (int s = 1; s <= 10; s++) {  // falha em cada passo
        FakeCg cg;
        FakeOps ops;
        ops.fail_step = s;
        ops.fail_err = 20 + s;
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, plan);
        char nm[64];
        snprintf(nm, sizeof nm, "falha-no-passo-%d", s);
        check(nm, is_failure(o, SpawnWhy::Child) && int(o.step) == s && o.err == 20 + s && cg.log == "ckr" &&
                      !exists(dir) && no_children() && open_fds() == fds0);
    }
    {  // cgroup recusado: nem fork
        FakeCg cg;
        cg.create_err = EACCES;
        FakeOps ops;
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, plan);
        check("cgroup-recusado", is_failure(o, SpawnWhy::Cgroup) && o.err == EACCES && cg.log == "c" && no_children());
    }
    {  // pasta velha que esvazia depois de algumas tentativas
        mkdir(dir.c_str(), 0755);
        FakeCg cg;
        cg.busy = 3;
        FakeOps ops;
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, plan);
        check("velha-recriada", o.code == kSpOk && cg.log == "ckrrrrc");
        check("velha-app-vivo", alive_then_stop(o.pid));
        rmdir(dir.c_str());
    }
    {  // pasta velha e kill que falha, mas ja esta vazia
        mkdir(dir.c_str(), 0755);
        FakeCg cg;
        cg.kill_err = ENOENT;
        FakeOps ops;
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, plan);
        check("velha-vazia-sem-cgroup.kill", o.code == kSpOk && cg.log == "ckrc");
        alive_then_stop(o.pid);
        rmdir(dir.c_str());
    }
    {  // pasta velha teimosa
        mkdir(dir.c_str(), 0755);
        FakeCg cg;
        cg.busy = -1;
        FakeOps ops;
        SpawnEnv env{&cg, &ops, 150};
        const int64_t t0 = now_ms();
        const SpawnOutcome o = spawn_app(env, plan);
        const int64_t dt = now_ms() - t0;
        check("teimosa-falha", is_failure(o, SpawnWhy::StaleCgroup) && o.err == EBUSY);
        check("teimosa-espera-o-prazo", dt >= 150 && dt < 1500);
        check("teimosa-um-kill-sem-recriar", cg.count('k') == 1 && cg.count('c') == 1 && no_children());
        rmdir(dir.c_str());
    }
    {  // recriar falha: uma vez so
        mkdir(dir.c_str(), 0755);
        FakeCg cg;
        cg.second_err = EEXIST;
        FakeOps ops;
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, plan);
        check("recria-so-uma-vez", is_failure(o, SpawnWhy::StaleCgroup) && o.err == EEXIST && cg.log == "ckrc");
        rmdir(dir.c_str());
    }
    {  // filho preso antes do exec
        FakeCg cg;
        FakeOps ops;
        ops.hang_step = int(ChildStep::ChangeDir);
        SpawnEnv env{&cg, &ops, 2000, 200};
        const int64_t t0 = now_ms();
        const SpawnOutcome o = spawn_app(env, plan);
        const int64_t dt = now_ms() - t0;
        check("preso-timeout", is_failure(o, SpawnWhy::Timeout) && o.err == ETIMEDOUT);
        check("preso-no-prazo", dt >= 200 && dt < 900);
        check("preso-desfeito", cg.log == "ckr" && !exists(dir) && no_children() && open_fds() == fds0);
    }
    {  // stdio fechado no spawnd: o cano nao pode cair em 0, 1 ou 2
        fflush(stdout);
        const pid_t p = fork();
        if (p == 0) {
            close(0);
            close(1);
            close(2);
            FakeCg cg;
            FakeOps ops;
            ops.fail_step = int(ChildStep::Exec);
            ops.fail_err = ENOEXEC;
            SpawnEnv env{&cg, &ops};
            const SpawnOutcome o = spawn_app(env, plan);
            if (!(is_failure(o, SpawnWhy::Child) && o.err == ENOEXEC)) _exit(1);
            ops.fail_step = 0;
            const SpawnOutcome k = spawn_app(env, plan);
            if (k.code != kSpOk || !alive_then_stop(k.pid)) _exit(2);
            _exit(open_fds() == fds0 - 3 ? 0 : 3);
        }
        int st = 0;
        check("stdio-fechado", waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0);
        rmdir(dir.c_str());
    }
    {  // argumentos ruins: nada e feito
        FakeCg cg;
        FakeOps ops;
        SpawnEnv a{nullptr, &ops}, b{&cg, nullptr}, c{&cg, &ops, -1}, d{&cg, &ops, 0, -1};
        check("args-nulos-ou-negativos", is_failure(spawn_app(a, plan), SpawnWhy::Args) &&
                                             is_failure(spawn_app(b, plan), SpawnWhy::Args) &&
                                             is_failure(spawn_app(c, plan), SpawnWhy::Args) &&
                                             is_failure(spawn_app(d, plan), SpawnWhy::Args) && cg.log.empty());
    }

    const bool root = geteuid() == 0;
    if (root) {
        {  // sem CAP_KILL e sem cgroup.kill, o filho de outro uid nao morre: nao pode travar
            fflush(stdout);
            const pid_t p = fork();
            if (p == 0) {
                struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
                struct __user_cap_data_struct d[2];
                if (syscall(SYS_capget, &h, d) != 0) _exit(1);
                d[0].effective &= ~(1u << CAP_KILL);
                if (syscall(SYS_capset, &h, d) != 0) _exit(2);
                FakeCg cg;
                cg.kill_err = ENOENT;
                FakeOps ops;
                ops.hang_step = int(ChildStep::NoNewPrivs);
                ops.switch_uid = kAppUid;
                SpawnEnv env{&cg, &ops, 100, 200};
                const int64_t t0 = now_ms();
                const SpawnOutcome o = spawn_app(env, plan);
                if (!is_failure(o, SpawnWhy::Timeout)) _exit(3);
                if (now_ms() - t0 > 3000) _exit(4);
                _exit(waitpid(-1, nullptr, WNOHANG) == 0 ? 0 : 5);  // o filho segue vivo
            }
            int st = 0;
            check("root-sem-CAP_KILL-nao-trava", waitpid(p, &st, 0) == p && WIFEXITED(st) && WEXITSTATUS(st) == 0);
            rmdir(dir.c_str());
        }
        {  // cadeia inteira com as operacoes reais; o cgroup e uma pasta comum
            const std::string R = T + "/root";
            const char* parts[] = {"",
                                   "/apps",
                                   "/apps/br.exemplo.selftest",
                                   "/apps/br.exemplo.selftest/current",
                                   "/apps/br.exemplo.selftest/current/bin",
                                   "/data",
                                   "/data/br.exemplo.selftest",
                                   "/cg"};
            for (const char* s : parts) mkdir((R + s).c_str(), 0755);
            const LaunchPlan p = make_plan(R, R + "/cg");
            struct ProcsCg : FakeCg {  // o kernel criaria o cgroup.procs
                int create(const char* d, const AppLimits& l) override {
                    const int e = FakeCg::create(d, l);
                    if (e == 0) close(open((std::string(d) + "/cgroup.procs").c_str(), O_WRONLY | O_CREAT, 0644));
                    return e;
                }
            } cg;
            RealChildOps ops;
            // o app de mentira e este teste, dinamico (e, sob sanitizador, le o /proc): o resto
            // do sistema que ele precisa entra como leitura extra
            for (const char* d : {"/usr", "/etc", "/proc"}) ops.add_read_dir(d);
            SpawnEnv env{&cg, &ops};
            check("root-prepara-o-app", copy_self(p.exec_path));
            const SpawnOutcome o = spawn_app(env, p);
            int st = 0;
            check("root-cadeia-ok", o.code == kSpOk && o.pid > 0);
            check("root-cadeia-app-com-o-uid-certo",
                  o.pid > 0 && waitpid(o.pid, &st, 0) == o.pid && WIFEXITED(st) && WEXITSTATUS(st) == 0);
        }
    } else {
        printf("pulado: spawn_app com operacoes reais e sem CAP_KILL (precisa de root)\n");
    }

    // cgroup v2 de verdade: pasta velha com processo dentro e morta e removida
    bool ran = false;
    for (const char* r : {"/sys/fs/cgroup", "/sys/fs/cgroup/unified"}) {
        const std::string base = std::string(r) + "/fso-test-spawn-" + std::to_string(getpid());
        if (access((std::string(r) + "/cgroup.procs").c_str(), W_OK) != 0 || mkdir(base.c_str(), 0755) != 0) continue;
        ran = true;
        const LaunchPlan p = make_plan(T, base);
        mkdir(p.cgroup, 0755);
        int ready[2];
        if (pipe(ready) != 0) abort();
        fflush(stdout);
        const pid_t old = fork();
        if (old == 0) {
            RealChildOps o;
            const char ok = o.join_cgroup(p.cgroup) == 0 ? 1 : 0;
            if (write(ready[1], &ok, 1) != 1) _exit(1);
            alarm(10);
            for (;;) pause();
        }
        char ok = 0;
        check("real-velha-com-processo", read(ready[0], &ok, 1) == 1 && ok == 1);
        close(ready[0]);
        close(ready[1]);
        RealCgroupDriver cg;
        FakeOps ops;
        SpawnEnv env{&cg, &ops};
        const SpawnOutcome o = spawn_app(env, p);
        int st = 0;
        check("real-velha-processo-morto",
              waitpid(old, &st, 0) == old && WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);
        // sem controladores nesta raiz, o segundo create falha (ENOENT) e desfaz a pasta
        if (o.code == kSpOk) {
            check("real-velha-recriada", alive_then_stop(o.pid));
            cg_kill(p.cgroup);
        } else {
            check("real-velha-removida-e-recriacao-desfeita",
                  is_failure(o, SpawnWhy::StaleCgroup) && o.err == ENOENT && !exists(p.cgroup));
        }
        rmdir(p.cgroup);
        check("real-limpou", rmdir(base.c_str()) == 0);
        break;
    }
    if (!ran) printf("pulado: spawn_app com cgroup v2 de verdade (precisa de root e de um cgroup v2 montado)\n");

    rm_rf(tmp);
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
