// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O mesmo binario e o teste e a "sonda": com --probe ele imprime o que o processo recebeu
// (uid, permissoes, limites, cgroup...) e o teste le isso do arquivo de log do servico.
#include "start.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <grp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <map>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

extern char** environ;

static int probe() {
    FILE* f = fopen("/proc/self/status", "r");
    char line[256];
    while (f && fgets(line, sizeof line, f)) {
        if (!strncmp(line, "Uid:", 4) || !strncmp(line, "Gid:", 4) || !strncmp(line, "Groups:", 7) || !strncmp(line, "CapInh:", 7) ||
            !strncmp(line, "CapPrm:", 7) || !strncmp(line, "CapEff:", 7) || !strncmp(line, "CapBnd:", 7) || !strncmp(line, "CapAmb:", 7) ||
            !strncmp(line, "NoNewPrivs:", 11) || !strncmp(line, "SigBlk:", 7) || !strncmp(line, "SigIgn:", 7))
            fputs(line, stdout);
    }
    if (f) fclose(f);
    struct rlimit rl;
    getrlimit(RLIMIT_NOFILE, &rl);
    printf("nofile: %lu %lu\n", (unsigned long)rl.rlim_cur, (unsigned long)rl.rlim_max);
    printf("sid: %d pid: %d\n", int(getsid(0)), int(getpid()));
    std::string fds;
    if (DIR* d = opendir("/proc/self/fd")) {
        const int self = dirfd(d);
        while (dirent* e = readdir(d)) {
            if (e->d_name[0] == '.' || atoi(e->d_name) == self) continue;
            fds += std::string(e->d_name) + ",";
        }
        closedir(d);
    }
    printf("fds: %s\n", fds.c_str());
    for (char** e = environ; *e; e++) printf("env: %s\n", *e);
    char in[64] = {0};
    const ssize_t n = read(0, in, sizeof in);
    printf("stdin: %zd\n", n);
    fflush(stdout);
    return 0;
}

static std::string slurp(const std::string& p) {
    std::string s;
    if (FILE* f = fopen(p.c_str(), "r")) {
        char b[512];
        size_t n;
        while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        fclose(f);
    }
    return s;
}
static std::string field(const std::string& out, const char* key) {
    const size_t k = out.find(std::string(key));
    if (k == std::string::npos) return "<nada>";
    size_t a = k + strlen(key);
    while (a < out.size() && (out[a] == ' ' || out[a] == '\t')) a++;
    const size_t e = out.find('\n', a);
    return out.substr(a, e - a);
}

static ServiceSpec make(const char* name, bool root, uint32_t uid, uint64_t caps, uint32_t nofile, const char* exe, const char* arg) {
    ServiceSpec s;
    memset(&s, 0, sizeof s);
    snprintf(s.name, sizeof s.name, "%s", name);
    s.root = root;
    s.uid = s.gid = uid;
    s.caps = caps;
    s.nofile = nofile;
    snprintf(s.argv[0], sizeof s.argv[0], "%s", exe);
    s.argc = 1;
    if (arg) {
        snprintf(s.argv[1], sizeof s.argv[1], "%s", arg);
        s.argc = 2;
    }
    return s;
}

static int wait_exit(pid_t pid) {
    int st = 0;
    while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
    return WIFEXITED(st) ? WEXITSTATUS(st) : 1000 + WTERMSIG(st);
}

static int open_log(const std::string& path) {
    int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd >= 0 && fd < 3) {
        const int n = fcntl(fd, F_DUPFD_CLOEXEC, 3);
        close(fd);
        fd = n;
    }
    fchmod(fd, 0666);
    return fd;
}

int main(int argc, char** argv) {
    if (argc >= 2 && !strcmp(argv[1], "--probe")) return probe();

    // a sonda numa pasta que qualquer uid atravessa
    char dir[160];
    const char* tmp = getenv("TMPDIR");  // no Termux nao existe /tmp
    snprintf(dir, sizeof dir, "%s/fso-start-%d", tmp && tmp[0] ? tmp : "/tmp", int(getpid()));
    if (mkdir(dir, 0755) != 0) {
        printf("FALHOU pasta-temporaria (%s): %s\n", dir, strerror(errno));
        return 1;
    }
    chmod(dir, 0777);
    const std::string probe_exe = std::string(dir) + "/probe";
    {
        const std::string self = slurp("/proc/self/exe");
        FILE* f = fopen(probe_exe.c_str(), "w");
        if (!f) {
            printf("FALHOU copia-da-sonda (%s): %s\n", probe_exe.c_str(), strerror(errno));
            return 1;
        }
        fwrite(self.data(), 1, self.size(), f);
        fclose(f);
        chmod(probe_exe.c_str(), 0755);
    }
    const std::string logp = std::string(dir) + "/log";
    auto run_probe = [&](ServiceSpec spec, StartEnv env, std::string* out) {
        const int fd = open_log(logp);
        env.log_fd = fd;
        StartResult r = start_service(spec, env);
        if (r.ok) wait_exit(r.pid);
        close(fd);
        *out = slurp(logp);
        return r;
    };
    std::string out;

    {  // o init bloqueia SIGCHLD e ignora sinais; o servico nasce com a mascara original e nada ignorado
        auto sig_line = [](const std::string& text, const char* key) {
            const size_t at = text.find(key);
            if (at == std::string::npos) return std::string("?");
            const size_t eol = text.find('\n', at);
            std::string v = text.substr(at + strlen(key), eol - at - strlen(key));
            while (!v.empty() && (v[0] == ' ' || v[0] == '\t')) v.erase(0, 1);
            return v;
        };
        const std::string orig = sig_line(slurp("/proc/self/status"), "SigBlk:");
        sigset_t add, old;
        sigemptyset(&add);
        sigaddset(&add, SIGCHLD);
        sigaddset(&add, SIGUSR2);
        sigprocmask(SIG_BLOCK, &add, &old);
        struct sigaction ign, o1, o2;
        memset(&ign, 0, sizeof ign);
        ign.sa_handler = SIG_IGN;
        sigaction(SIGPIPE, &ign, &o1);
        sigaction(SIGUSR1, &ign, &o2);
        ServiceSpec s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
        const StartResult r = run_probe(s, StartEnv(), &out);
        sigaction(SIGPIPE, &o1, nullptr);
        sigaction(SIGUSR1, &o2, nullptr);
        sigprocmask(SIG_SETMASK, &old, nullptr);
        check("sinais-servico-inicia", r.ok);
        // o sinal 32 (bit 31) a bionic bloqueia em todo processo no Termux: fora da comparacao
        auto sem32 = [](const std::string& hex) {
            return hex == "?" ? hex : std::to_string(strtoull(hex.c_str(), nullptr, 16) & ~0x80000000ULL);
        };
        check("sinais-mascara-original-do-pai-sem-os-do-init", sem32(sig_line(out, "SigBlk:")) == sem32(orig) && sig_line(out, "SigBlk:") != "?");
        // no Termux o shell herda sinais de tempo real ignorados (visto: 38) que o filho nao consegue
        // limpar; so os sinais 1 a 31 contam aqui
        const std::string ign_out = sig_line(out, "SigIgn:");
        const bool ign_ok = ign_out != "?" && (strtoull(ign_out.c_str(), nullptr, 16) & 0x7fffffffULL) == 0;
        if (!ign_ok) fprintf(stderr, "DIAG sinais: filho SigIgn=%s SigBlk=%s pai SigBlk=%s\n", ign_out.c_str(), sig_line(out, "SigBlk:").c_str(), orig.c_str());
        check("sinais-nada-ignorado", ign_ok);
    }
    {  // servico root, o caminho feliz
        ServiceSpec s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
        const StartResult r = run_probe(s, StartEnv(), &out);
        check("root-inicia", r.ok && r.pid > 1 && r.step == StartStep::None && r.err == 0);
        check("root-sessao-propria", field(out, "sid:") == field(out, "pid:").substr(0, field(out, "pid:").size()) || [&] {
            const std::string v = field(out, "sid:");  // "SID pid: PID"
            const size_t p = v.find(" pid: ");
            return p != std::string::npos && v.substr(0, p) == v.substr(p + 6);
        }());
        check("stdin-e-dev-null", field(out, "stdin:") == "0");
        check("so-0-1-2-abertos", field(out, "fds:") == "0,1,2,");
        check("ambiente-root", out.find("env: PATH=/bin:/sbin:/usr/bin:/usr/sbin\n") != std::string::npos &&
                                   out.find("env: HOME=/root\n") != std::string::npos && out.find("env: TERM=") == std::string::npos);
        size_t n_env = 0;
        for (size_t p = out.find("env: "); p != std::string::npos; p = out.find("env: ", p + 1)) n_env++;
        check("ambiente-so-dois", n_env == 2);
    }
    {  // com terminal: o servico o recebe como entrada e saida, e ganha TERM
        const int master = posix_openpt(O_RDWR | O_NOCTTY);
        if (master < 0 || grantpt(master) != 0 || unlockpt(master) != 0 || !ptsname(master)) {
            printf("pulado terminal (sem pty neste ambiente)\n");
        } else {
            ServiceSpec s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
            snprintf(s.tty, sizeof s.tty, "%s", ptsname(master));
            const StartResult r = start_service(s, StartEnv());
            check("tty-inicia", r.ok);
            std::string got;
            if (r.ok) {
                for (int i = 0; i < 100; i++) {  // ate 10 s, ate o fim da saida
                    struct pollfd p = {master, POLLIN, 0};
                    if (poll(&p, 1, 100) > 0) {
                        char b[512];
                        const ssize_t n = read(master, b, sizeof b);
                        if (n <= 0) break;  // EIO: o lado do servico fechou
                        got.append(b, size_t(n));
                    } else if (waitpid(r.pid, nullptr, WNOHANG) == r.pid) {
                        break;
                    }
                }
                kill(r.pid, SIGKILL);  // se ainda vivo (o teste nao pode travar)
                waitpid(r.pid, nullptr, 0);
            }
            check("tty-term-linux", got.find("env: TERM=linux") != std::string::npos);
            check("tty-saida-no-terminal", got.find("sid:") != std::string::npos);
            check("tty-so-0-1-2", got.find("fds: 0,1,2,") != std::string::npos);
            close(master);
        }
    }
    {  // limite de arquivos (baixar vale para qualquer um)
        ServiceSpec s = make("probe", true, 0, 0, 256, probe_exe.c_str(), "--probe");
        run_probe(s, StartEnv(), &out);
        check("nofile-aplicado", field(out, "nofile:") == "256 256");
    }
    {  // falhas de passo, com o passo certo
        ServiceSpec s = make("probe", true, 0, 0, 0, "/nao/existe", nullptr);
        StartResult r = start_service(s, StartEnv());
        check("exec-inexistente", !r.ok && r.step == StartStep::Exec && r.err == ENOENT && r.pid == -1);
        check("sem-processo-sobrando", waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD);

        s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
        snprintf(s.tty, sizeof s.tty, "/dev/nao-existe-fso");
        r = start_service(s, StartEnv());
        check("tty-inexistente", !r.ok && r.step == StartStep::Tty && r.err == ENOENT);

        s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
        snprintf(s.delegate, sizeof s.delegate, "fso");
        StartEnv env;
        const std::string cg = std::string(dir) + "/cg";
        env.cgroot = cg.c_str();
        r = start_service(s, env);
        check("cgroup-ausente", !r.ok && r.step == StartStep::JoinCgroup && r.err == ENOENT);

        s = make("probe", true, 0, 0, 0, "bin/x", nullptr);
        r = start_service(s, StartEnv());
        check("exe-relativo-recusado", !r.ok && r.err == EINVAL && r.step == StartStep::None);
        s.argc = 0;
        check("sem-argv-recusado", !start_service(s, StartEnv()).ok);
        s = make("probe", true, 0, 0, 0, probe_exe.c_str(), nullptr);
        StartEnv neg;
        neg.timeout_ms = -1;
        check("prazo-negativo-recusado", !start_service(s, neg).ok);

        // dono do exec sem permissao de execucao: o erro vem do exec
        const std::string noexec = std::string(dir) + "/noexec";
        FILE* f = fopen(noexec.c_str(), "w");
        fputs("x", f);
        fclose(f);
        chmod(noexec.c_str(), 0644);
        s = make("probe", true, 0, 0, 0, noexec.c_str(), nullptr);
        r = start_service(s, StartEnv());
        check("exec-sem-permissao", !r.ok && r.step == StartStep::Exec && (r.err == EACCES || r.err == ENOEXEC));
    }
    {  // entrar no cgroup: o pid do filho vai para o arquivo
        const std::string cg = std::string(dir) + "/cg";
        mkdir(cg.c_str(), 0777);
        mkdir((cg + "/fso").c_str(), 0777);
        mkdir((cg + "/fso/probe").c_str(), 0777);
        const std::string procs = cg + "/fso/probe/cgroup.procs";
        FILE* f = fopen(procs.c_str(), "w");
        fclose(f);
        ServiceSpec s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
        snprintf(s.delegate, sizeof s.delegate, "fso");
        StartEnv env;
        env.cgroot = cg.c_str();
        const int fd = open_log(logp);
        env.log_fd = fd;
        const StartResult r = start_service(s, env);
        if (r.ok) wait_exit(r.pid);
        close(fd);
        out = slurp(logp);
        check("cgroup-pid-escrito", r.ok && slurp(procs) == std::to_string(int(r.pid)));
        check("cgroup-fds-limpos", field(out, "fds:") == "0,1,2,");
    }
    {  // prazo: o arquivo do cgroup e um FIFO sem leitor, o filho trava no open
        const std::string cg = std::string(dir) + "/cg";
        const std::string fifo = cg + "/fso/probe/cgroup.procs";
        unlink(fifo.c_str());
        if (mkfifo(fifo.c_str(), 0666) != 0) {
            printf("pulado prazo (sem mkfifo)\n");
        } else {
            ServiceSpec s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
            snprintf(s.delegate, sizeof s.delegate, "fso");
            StartEnv env;
            env.cgroot = cg.c_str();
            env.timeout_ms = 300;
            const StartResult r = start_service(s, env);
            check("prazo-estourado", !r.ok && r.err == ETIMEDOUT && r.pid == -1);
            check("prazo-sem-processo-sobrando", waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD);
            unlink(fifo.c_str());
        }
    }
    {  // saida do servico: log_fd, e /dev/null sem ele
        ServiceSpec s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
        StartEnv env;  // log_fd = -1
        const StartResult r = start_service(s, env);
        check("sem-log-inicia", r.ok);
        if (r.ok) wait_exit(r.pid);
        // o filho que sai logo (exit 0 na hora) continua sendo "iniciado": o exec aconteceu
        s = make("probe", true, 0, 0, 0, "/bin/true", nullptr);
        const StartResult t = start_service(s, StartEnv());
        check("sai-na-hora-ainda-e-iniciado", t.ok);
        if (t.ok) check("saida-0", wait_exit(t.pid) == 0);
    }
    {  // nenhum descritor vaza para o servico, mesmo com outros abertos no pai
        const int extra = open("/dev/null", O_RDONLY);  // SEM close-on-exec de proposito
        const int extra2 = dup(extra);
        fcntl(extra, F_SETFD, 0);
        fcntl(extra2, F_SETFD, 0);
        ServiceSpec s = make("probe", true, 0, 0, 0, probe_exe.c_str(), "--probe");
        run_probe(s, StartEnv(), &out);
        check("fd-do-pai-nao-vaza", field(out, "fds:") == "0,1,2,");
        close(extra);
        close(extra2);
    }

    // com root de verdade: a identidade e as permissoes do spawnd
    if (geteuid() == 0) {
        const uint64_t mask = (uint64_t(1) << 6) | (uint64_t(1) << 7);  // CAP_SETGID, CAP_SETUID
        struct rlimit cur;  // sem CAP_SYS_RESOURCE (contêiner) o teto e o do ambiente: 32768 so se couber
        getrlimit(RLIMIT_NOFILE, &cur);
        const uint32_t nf = cur.rlim_max < 32768 ? uint32_t(cur.rlim_max) : 32768u;
        const std::string nfs = std::to_string(nf) + " " + std::to_string(nf);
        ServiceSpec s = make("probe", false, 1010, mask, nf, probe_exe.c_str(), "--probe");
        const gid_t extra_group = 4242;  // o pai tem um grupo extra: o servico nao pode herdar
        const bool had_group = setgroups(1, &extra_group) == 0;
        const StartResult r = run_probe(s, StartEnv(), &out);
        if (had_group) setgroups(0, nullptr);
        if (!r.ok && (r.step == StartStep::Groups || r.step == StartStep::Gid || r.step == StartStep::Uid || r.step == StartStep::Bounding ||
                      r.step == StartStep::KeepCaps || r.err == EPERM || r.err == ENOSYS || r.err == EPROTO)) {
            printf("pulado identidade (este ambiente nao deixa trocar de uid: passo %d, errno %d)\n", int(r.step), r.err);
        } else {
            check("uid-inicia", r.ok);
            check("uid-1010", field(out, "Uid:") == "1010\t1010\t1010\t1010");
            check("gid-1010", field(out, "Gid:") == "1010\t1010\t1010\t1010");
            check("sem-grupos-extras", field(out, "Groups:").empty() || field(out, "Groups:") == "");
            check("caps-effective", field(out, "CapEff:") == "00000000000000c0");
            check("caps-permitted", field(out, "CapPrm:") == "00000000000000c0");
            check("caps-inheritable", field(out, "CapInh:") == "00000000000000c0");
            check("caps-ambient", field(out, "CapAmb:") == "00000000000000c0");
            check("caps-bounding", field(out, "CapBnd:") == "00000000000000c0");
            check("no-new-privs", field(out, "NoNewPrivs:") == "1");
            check("nofile-32768", field(out, "nofile:") == nfs);
            check("uid-fds-limpos", field(out, "fds:") == "0,1,2,");
            check("ambiente-nao-root", out.find("env: HOME=/\n") != std::string::npos && out.find("env: HOME=/root") == std::string::npos &&
                                           out.find("env: TERM=") == std::string::npos);

            s = make("probe", false, 1011, 0, 0, probe_exe.c_str(), "--probe");
            run_probe(s, StartEnv(), &out);
            check("sem-caps-uid", field(out, "Uid:") == "1011\t1011\t1011\t1011");
            check("sem-caps-tudo-zero", field(out, "CapEff:") == "0000000000000000" && field(out, "CapPrm:") == "0000000000000000" &&
                                            field(out, "CapAmb:") == "0000000000000000" && field(out, "CapBnd:") == "0000000000000000");
        }
    } else {
        printf("pulado identidade (precisa de root)\n");
    }

    {  // limpeza
        std::string cmd = std::string("rm -rf ") + dir;
        if (system(cmd.c_str()) != 0) {}
    }
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
