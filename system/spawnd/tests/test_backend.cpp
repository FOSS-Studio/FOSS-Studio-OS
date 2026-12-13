// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// AppBackend (backend.h). O registro e montado com as funcoes do instalador; o fork, o
// cano e o exec sao de verdade; o cgroup e uma pasta comum e os passos do filho sao um
// falso que no exec roda este proprio teste como app. No fim, o backend ligado a um
// SpawnServer de verdade, por um socketpair.
#include "backend.h"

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
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const uint64_t MiB = uint64_t(1) << 20;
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
// Nunca kill(-1) nem kill(0): um pid ruim (-1 = "todos os processos") derrubaria a maquina.
static void safe_kill(pid_t pid, int sig) {
    if (pid > 1) ::kill(pid, sig);
}
static bool no_children() { return waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD; }

static bool add_app(const char* root, const char* id, uint32_t uid, AppState st) {
    AppRecord rec;
    memset(&rec, 0, sizeof rec);
    rec.uid = uid;
    rec.version[0] = 1;
    memcpy(rec.key_hex, kKey, 65);
    rec.state = st;
    if (reg_write_app(root, id, rec) != RegError::Ok) return false;
    char text[600];
    snprintf(text, sizeof text,
             "format = 1\nid = \"%s\"\nname = \"Calculator\"\nversion = \"1.0.0\"\narchitecture = \"aarch64\"\n"
             "type = \"app\"\napi_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"bin/calc\"\nlicense = \"MIT\"\n",
             id);
    return reg_write_manifest(root, id, (const uint8_t*)text, strlen(text)) == RegError::Ok;
}

static bool put(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    const bool ok = fputs(text, f) >= 0;
    return fclose(f) == 0 && ok;
}

// Pasta comum no lugar do cgroup. kill_target: quem morre no kill (o cgroup.kill do kernel).
struct FakeCg : CgroupDriver {
    std::string log;
    int busy = 0;  // vezes que o remove ainda diz EBUSY (-1 = sempre)
    pid_t kill_target = -1;
    uint32_t state_calls = 0, last_state = 99;
    uint64_t last_mem = 0;
    std::string last_state_dir;
    AppLimits seen{};
    int create(const char* dir, const AppLimits& l) override {
        log += 'c';
        seen = l;
        return mkdir(dir, 0755) == 0 ? 0 : errno;
    }
    int kill(const char*) override {
        log += 'k';
        safe_kill(kill_target, SIGKILL);
        return 0;
    }
    int remove(const char* dir) override {
        log += 'r';
        if (busy != 0) {
            if (busy > 0) busy--;
            return EBUSY;
        }
        return rmdir(dir) == 0 ? 0 : errno;
    }
    int set_state(const char* dir, uint64_t mem, uint32_t st) override {
        state_calls++;
        last_state_dir = dir;
        last_mem = mem;
        last_state = st;
        return 0;
    }
    int count(char c) const {
        int n = 0;
        for (char x : log) n += x == c;
        return n;
    }
};

// Passos de mentira: falha no passo pedido; no exec, este teste vira o app.
struct FakeOps : ChildOps {
    int fail_step = 0, fail_err = EPERM;
    const char* app = "app-dorme";
    int at(ChildStep s) { return fail_step == int(s) ? fail_err : 0; }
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

// Espera o proximo fim por ate ms.
static bool wait_exit(AppBackend& be, AppExit* x, int ms) {
    const int64_t end = now_ms() + ms;
    while (now_ms() < end) {
        if (be.next_exit(x)) return true;
        usleep(5000);
    }
    return false;
}

static bool uid_fn_1002(int, void*, uint32_t* uid) {
    *uid = 1002;
    return true;
}

int main(int argc, char** argv) {
    if (argc == 1 && strcmp(argv[0], "app-dorme") == 0) {
        alarm(30);
        for (;;) pause();
    }
    if (argc == 1 && strcmp(argv[0], "app-sai") == 0) return 7;

    alarm(120);
    char tpl[256];
    const char* td = getenv("TMPDIR");
    snprintf(tpl, sizeof tpl, "%s/fso-backend-XXXXXX", td && *td ? td : "/tmp");
    char* tmp = mkdtemp(tpl);
    check("tmpdir", tmp != nullptr);
    if (!tmp) return 1;
    chmod(tmp, 0755);
    const std::string T = tmp;
    check("registro-pronto", reg_init(tmp) == RegError::Ok);
    check("cgroup-base", mkdir((T + "/cg").c_str(), 0755) == 0);
    const std::string CG = T + "/cg";
    check("apps-instalados", add_app(tmp, "br.exemplo.um", 10000, AppState::Installed) &&
                                 add_app(tmp, "br.exemplo.dois", 10001, AppState::Installed) &&
                                 add_app(tmp, "br.exemplo.tres", 10002, AppState::Installed) &&
                                 add_app(tmp, "br.exemplo.fora", 10003, AppState::Removed));

    // MemTotal
    {
        uint64_t v = 7;
        check("meminfo-8GB", put(T + "/mi1", "MemFree:   100 kB\nMemTotal:       8192000 kB\nBuffers: 1 kB\n") &&
                                 read_mem_total((T + "/mi1").c_str(), &v) && v == 8192000ull * 1024);
        check("meminfo-sem-linha", put(T + "/mi2", "MemFree: 1 kB\n") && !read_mem_total((T + "/mi2").c_str(), &v) && v == 0);
        check("meminfo-sem-unidade", put(T + "/mi3", "MemTotal: 100\n") && !read_mem_total((T + "/mi3").c_str(), &v));
        check("meminfo-lixo", put(T + "/mi4", "MemTotal: abc kB\n") && !read_mem_total((T + "/mi4").c_str(), &v));
        check("meminfo-zero", put(T + "/mi5", "MemTotal: 0 kB\n") && !read_mem_total((T + "/mi5").c_str(), &v));
        check("meminfo-estoura", put(T + "/mi6", "MemTotal: 99999999999999999999 kB\n") && !read_mem_total((T + "/mi6").c_str(), &v));
        check("meminfo-estoura-na-conta", put(T + "/mi7", "MemTotal: 18446744073709551615 kB\n") && !read_mem_total((T + "/mi7").c_str(), &v));
        check("meminfo-nao-existe", !read_mem_total((T + "/nao-existe").c_str(), &v));
        uint64_t real = 0;
        check("meminfo-do-sistema", read_mem_total("/proc/meminfo", &real) && real >= kMemTotalMin);
    }

    const int fds0 = open_fds();
    FakeCg cg;
    FakeOps ops;
    AppBackend be(tmp, CG.c_str(), 8192 * MiB, &cg, &ops, 300);

    // installed
    check("instalado", be.installed(10000) && be.installed(10002));
    check("nao-instalado", !be.installed(10009) && !be.installed(10003));  // 10003: removido

    // spawn e erros
    check("spawn-uid-ruim", be.spawn(9999) == kSpBadUid && be.spawn(20000) == kSpBadUid && cg.log.empty());
    check("spawn-nao-instalado", be.spawn(10009) == kSpNotInstalled && be.spawn(10003) == kSpNotInstalled && cg.log.empty());
    {
        FakeOps bad;
        bad.fail_step = int(ChildStep::SetUid);
        FakeCg c2;
        AppBackend b2(tmp, CG.c_str(), 8192 * MiB, &c2, &bad);
        check("spawn-passo-falha-3", b2.spawn(10000) == kSpFailed && b2.pid_of(10000) == -1 && b2.running() == 0);
        check("spawn-passo-falha-desfaz", c2.log == "ckr" && !exists(CG + "/app-10000") && no_children());
        AppBackend b3(tmp, "relativo", 8192 * MiB, &c2, &bad);
        check("spawn-base-cgroup-ruim-3", b3.spawn(10000) == kSpFailed);
        AppBackend b4(tmp, CG.c_str(), 1 * MiB, &c2, &bad);
        check("spawn-memtotal-pequeno-3", b4.spawn(10000) == kSpFailed);
    }

    // sucesso, limites e app ja rodando
    {
        check("spawn-ok", be.spawn(10000) == kSpOk);
        const pid_t p = be.pid_of(10000);
        check("spawn-guarda-o-pid", p > 0 && be.running() == 1);
        check("spawn-cgroup-criado", exists(CG + "/app-10000") && cg.log == "c");
        check("spawn-limites-de-8GiB", cg.seen.mem_max == 5120 * MiB && cg.seen.pids_max == kPidsMax);
        check("spawn-de-novo-4", be.spawn(10000) == kSpRunning && be.running() == 1 && be.pid_of(10000) == p);
        check("pid-fora-da-faixa", be.pid_of(9999) == -1 && be.pid_of(20000) == -1 && be.pid_of(10001) == -1);

        // set_state e kill so para quem roda
        be.set_state(10000, kSpBackground);
        check("set_state-passa-dir-memtotal-estado",
              cg.state_calls == 1 && cg.last_state == kSpBackground && cg.last_mem == 8192 * MiB &&
                  cg.last_state_dir == CG + "/app-10000");
        be.set_state(10001, kSpBackground);
        be.set_state(9999, kSpBackground);
        be.kill_app(10001);
        be.kill_app(20000);
        check("set_state-e-kill-sem-app-nao-fazem-nada", cg.state_calls == 1 && cg.count('k') == 0);

        AppExit x;
        check("ainda-roda-sem-fim", !be.next_exit(&x) && be.pid_of(10000) == p);

        // kill: o cgroup.kill do falso mata; o fim chega por next_exit
        cg.log.clear();
        cg.kill_target = p;
        be.kill_app(10000);
        check("kill-escreve-no-cgroup", cg.count('k') == 1);
        check("kill-fim-por-sinal", wait_exit(be, &x, 3000) && x.uid == 10000 && x.how == kSpSignal && x.value == SIGKILL);
        check("fim-removeu-o-cgroup-antes", cg.log == "kkr" && !exists(CG + "/app-10000"));
        check("fim-libera-o-pid", be.pid_of(10000) == -1 && be.running() == 0 && no_children());
        cg.kill_target = -1;
    }

    // app que sai por conta propria, com codigo
    {
        ops.app = "app-sai";
        cg.log.clear();
        check("sai-spawn", be.spawn(10001) == kSpOk);
        AppExit x;
        check("sai-fim-por-saida", wait_exit(be, &x, 3000) && x.uid == 10001 && x.how == kSpExit && x.value == 7);
        check("sai-cgroup-removido", cg.log == "ckr" && !exists(CG + "/app-10001") && be.running() == 0);
        check("sai-sem-mais-fim", !be.next_exit(&x));
        ops.app = "app-dorme";
    }

    // varios apps ao mesmo tempo: so o que terminou aparece
    {
        check("tres-ao-mesmo-tempo", be.spawn(10000) == kSpOk && be.spawn(10001) == kSpOk && be.spawn(10002) == kSpOk &&
                                         be.running() == 3);
        const pid_t p1 = be.pid_of(10001);
        AppExit x;
        check("tres-nenhum-terminou", !be.next_exit(&x));
        safe_kill(p1, SIGTERM);
        check("tres-so-o-do-meio", wait_exit(be, &x, 3000) && x.uid == 10001 && x.how == kSpSignal && x.value == SIGTERM);
        check("tres-os-outros-seguem", be.running() == 2 && be.pid_of(10000) > 0 && be.pid_of(10002) > 0 &&
                                           exists(CG + "/app-10000") && exists(CG + "/app-10002") && !exists(CG + "/app-10001"));
        for (uint32_t u : {10000u, 10002u}) safe_kill(be.pid_of(u), SIGKILL);
        int n = 0;
        const int64_t end = now_ms() + 3000;
        while (n < 2 && now_ms() < end)
            if (be.next_exit(&x)) n++;
            else usleep(5000);
        check("tres-os-dois-que-faltavam", n == 2 && be.running() == 0 && no_children());
    }

    // pasta que demora a esvaziar: tenta de novo; se nao esvazia, o fim sai mesmo assim
    {
        cg.log.clear();
        cg.busy = 3;
        check("busy-spawn", be.spawn(10000) == kSpOk);
        safe_kill(be.pid_of(10000), SIGKILL);
        AppExit x;
        check("busy-tenta-de-novo", wait_exit(be, &x, 3000) && x.uid == 10000 && !exists(CG + "/app-10000"));
        check("busy-quatro-remove", cg.count('r') == 4);

        cg.busy = -1;
        check("teimosa-spawn", be.spawn(10000) == kSpOk);
        safe_kill(be.pid_of(10000), SIGKILL);
        const int64_t t0 = now_ms();
        check("teimosa-fim-sai-mesmo-assim", wait_exit(be, &x, 3000) && x.uid == 10000 && be.pid_of(10000) == -1);
        const int64_t dt = now_ms() - t0;
        check("teimosa-esperou-o-prazo", dt >= 300 && dt < 2500);
        check("teimosa-pasta-fica", exists(CG + "/app-10000"));
        cg.busy = 0;
        cg.log.clear();
        check("teimosa-proximo-spawn-limpa", be.spawn(10000) == kSpOk && cg.log == "ckrc" && be.pid_of(10000) > 0);
        safe_kill(be.pid_of(10000), SIGKILL);
        check("teimosa-limpou-de-vez", wait_exit(be, &x, 3000) && !exists(CG + "/app-10000"));
    }
    check("sem-fd-sobrando-e-sem-zumbi", open_fds() == fds0 && no_children());

    // ligado a um SpawnServer de verdade: SPAWN pelo socket, fim por EXITED
    {
        FakeCg c2;
        FakeOps o2;
        o2.app = "app-sai";
        AppBackend b(tmp, CG.c_str(), 8192 * MiB, &c2, &o2);
        SpawnServer srv(&b);
        srv.set_uid_fn(uid_fn_1002, nullptr);
        int sv[2];
        check("socketpair", socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) == 0);
        check("servidor-aceita", srv.add_client(sv[0]));
        uint8_t buf[kSpMaxSize];
        size_t n = 0;
        SpMsg m;
        memset(&m, 0, sizeof m);
        m.type = kSpSpawn;
        m.uid = 10002;
        check("encode-spawn", sp_encode(m, SpDir::ToServer, buf, sizeof buf, &n) && send(sv[1], buf, n, 0) == ssize_t(n));
        srv.poll(1000);
        SpMsg r;
        ssize_t got = recv(sv[1], buf, sizeof buf, 0);
        check("socket-spawn-result-0", got > 0 && sp_decode(buf, size_t(got), 0, SpDir::ToClient, &r) == SpDecodeError::Ok &&
                                           r.type == kSpResult && r.code == kSpOk);
        check("socket-tabela-diz-rodando", srv.table().running(10002));
        AppExit x;
        check("socket-app-terminou", wait_exit(b, &x, 3000) && x.uid == 10002 && x.how == kSpExit && x.value == 7);
        check("socket-notify-exited", srv.notify_exited(x.uid, x.how, x.value));
        got = recv(sv[1], buf, sizeof buf, 0);
        check("socket-exited-chega", got > 0 && sp_decode(buf, size_t(got), 0, SpDir::ToClient, &r) == SpDecodeError::Ok &&
                                         r.type == kSpExited && r.uid == 10002 && r.how == kSpExit && r.value == 7);
        check("socket-uid-liberado", !srv.table().running(10002) && !exists(CG + "/app-10002"));
        srv.shutdown();
        close(sv[1]);
    }
    check("fim-sem-zumbi", no_children());

    rm_rf(tmp);
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
