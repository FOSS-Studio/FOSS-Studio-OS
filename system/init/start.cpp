// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "start.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/capability.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <grp.h>

#ifndef PR_CAP_AMBIENT
#define PR_CAP_AMBIENT 47
#define PR_CAP_AMBIENT_RAISE 2
#define PR_CAP_AMBIENT_CLEAR_ALL 4
#endif
#ifndef PR_CAPBSET_READ
#define PR_CAPBSET_READ 23
#define PR_CAPBSET_DROP 24
#endif
#ifndef PR_SET_NO_NEW_PRIVS
#define PR_SET_NO_NEW_PRIVS 38
#endif

namespace {

constexpr int kCapScan = 64;
constexpr int kReportSize = 8;  // passo u32 + errno u32

int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

void report(int fd, StartStep step, int err) {
    uint32_t b[2] = {uint32_t(step), uint32_t(err)};
    ssize_t w;
    do w = write(fd, b, sizeof b);
    while (w < 0 && errno == EINTR);
}

void report_and_die(int fd, StartStep step, int err) {
    report(fd, step, err);
    _exit(127);
}

int set_caps(uint64_t mask) {
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
    struct __user_cap_data_struct d[2];
    d[0].permitted = d[0].effective = d[0].inheritable = uint32_t(mask);
    d[1].permitted = d[1].effective = d[1].inheritable = uint32_t(mask >> 32);
    return syscall(SYS_capset, &h, d) == 0 ? 0 : errno;
}

int drop_bounding(uint64_t keep) {
    for (int cap = 0; cap < kCapScan; cap++) {
        const int r = prctl(PR_CAPBSET_READ, cap, 0, 0, 0);
        if (r < 0) return errno == EINVAL ? 0 : errno;
        if (r == 1 && !((keep >> cap) & 1) && prctl(PR_CAPBSET_DROP, cap, 0, 0, 0) != 0) return errno;
    }
    return 0;
}

int set_ambient(uint64_t mask) {
    if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) != 0 && errno != EINVAL) return errno;
    for (int cap = 0; cap < kCapScan; cap++)
        if (((mask >> cap) & 1) && prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, cap, 0, 0) != 0) return errno;
    return 0;
}

int join_cgroup(const StartEnv& env, const ServiceSpec& sp) {
    char path[512];
    const int w = snprintf(path, sizeof path, "%s/%s/%s/cgroup.procs", env.cgroot, sp.delegate, sp.name);
    if (w <= 0 || size_t(w) >= sizeof path) return ENAMETOOLONG;
    const int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return errno;
    char b[24];
    const int n = snprintf(b, sizeof b, "%d", int(getpid()));
    ssize_t r;
    do r = write(fd, b, size_t(n));
    while (r < 0 && errno == EINTR);
    const int err = r < 0 ? errno : (r == n ? 0 : EIO);
    close(fd);
    return err;
}

int close_from_three(int keep) {
    if (syscall(SYS_close_range, 3u, uint32_t(keep - 1), 0) != 0 && errno != ENOSYS && errno != EINVAL) return errno;
    if (syscall(SYS_close_range, uint32_t(keep + 1), ~0u, 0) != 0) {
        if (errno != ENOSYS && errno != EINVAL) return errno;
        for (int fd = 3; fd < 4096; fd++)  // caminho lento
            if (fd != keep) close(fd);
    }
    return 0;
}

// O init bloqueia SIGCHLD para si e pode ignorar outros sinais; nada disso pode ir para o
// servico (a mascara e a disposicao "ignorar" sobrevivem ao exec).
void reset_signals() {
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);
    for (int sig = 1; sig < NSIG; sig++) {
        struct sigaction sa;
        if (sigaction(sig, nullptr, &sa) == 0 && !(sa.sa_flags & SA_SIGINFO) && sa.sa_handler == SIG_IGN) {
            memset(&sa, 0, sizeof sa);
            sa.sa_handler = SIG_DFL;
            sigaction(sig, &sa, nullptr);
        }
    }
}

[[noreturn]] void child(const ServiceSpec& sp, const StartEnv& env, int rfd) {
    reset_signals();
    auto fail = [&](StartStep s, int e) { report_and_die(rfd, s, e); };
    int ttyfd = -1;

    if (setsid() < 0) fail(StartStep::Setsid, errno);
    if (sp.tty[0]) {
        ttyfd = open(sp.tty, O_RDWR | O_NOCTTY | O_CLOEXEC);
        if (ttyfd < 0) fail(StartStep::Tty, errno);
        if (ioctl(ttyfd, TIOCSCTTY, 0) != 0) fail(StartStep::Tty, errno);
    }
    if (sp.delegate[0]) {
        const int e = join_cgroup(env, sp);
        if (e != 0) fail(StartStep::JoinCgroup, e);
    }
    if (sp.nofile != 0) {
        const struct rlimit rl = {sp.nofile, sp.nofile};
        if (setrlimit(RLIMIT_NOFILE, &rl) != 0) fail(StartStep::Rlimit, errno);
    }
    if (sp.uid != 0) {  // a identidade e as permissoes: so quem nao e root
        int e = drop_bounding(sp.caps);
        if (e != 0) fail(StartStep::Bounding, e);
        if (prctl(PR_SET_KEEPCAPS, 1, 0, 0, 0) != 0) fail(StartStep::KeepCaps, errno);
        if (setgroups(0, nullptr) != 0) fail(StartStep::Groups, errno);
        if (setresgid(sp.gid, sp.gid, sp.gid) != 0) fail(StartStep::Gid, errno);
        if (setresuid(sp.uid, sp.uid, sp.uid) != 0) fail(StartStep::Uid, errno);
        if ((e = set_caps(sp.caps)) != 0) fail(StartStep::Caps, e);
        if ((e = set_ambient(sp.caps)) != 0) fail(StartStep::Ambient, e);
        if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) fail(StartStep::NoNewPrivs, errno);
    }
    {
        const int nul = open("/dev/null", O_RDWR | O_CLOEXEC);
        if (nul < 0 && ttyfd < 0) fail(StartStep::Stdio, errno);
        const int in = ttyfd >= 0 ? ttyfd : nul;
        const int out = ttyfd >= 0 ? ttyfd : (env.log_fd >= 0 ? env.log_fd : nul);
        // dup2 sobre 0, 1 e 2 so depois de ter os tres de origem: nenhum deles e 0, 1 ou 2
        if (in < 3 || out < 3) fail(StartStep::Stdio, EBADF);
        if (dup2(in, 0) < 0 || dup2(out, 1) < 0 || dup2(out, 2) < 0) fail(StartStep::Stdio, errno);
    }
    {
        const int e = close_from_three(rfd);
        if (e != 0) fail(StartStep::CloseFds, e);
    }
    char* av[kSvcArgMax + 1];
    for (uint32_t i = 0; i < sp.argc; i++) av[i] = const_cast<char*>(sp.argv[i]);
    av[sp.argc] = nullptr;
    // ambiente fixo: PATH, HOME (/root so para root) e, se tem terminal, TERM
    char* envp[4];
    size_t ne = 0;
    envp[ne++] = const_cast<char*>("PATH=/bin:/sbin:/usr/bin:/usr/sbin");
    envp[ne++] = const_cast<char*>(sp.root ? "HOME=/root" : "HOME=/");
    if (sp.tty[0]) envp[ne++] = const_cast<char*>("TERM=linux");
    envp[ne] = nullptr;
    report(rfd, StartStep::None, 0);  // "vou dar o exec": sem isto, morrer antes dele pareceria exec feito
    execve(sp.argv[0], av, envp);
    fail(StartStep::Exec, errno);
    _exit(127);
}

bool above_stdio(int* fd) {
    if (*fd >= 3) return true;
    const int n = fcntl(*fd, F_DUPFD_CLOEXEC, 3);
    if (n < 0) return false;
    close(*fd);
    *fd = n;
    return true;
}

}  // namespace

StartResult start_service(const ServiceSpec& spec, const StartEnv& env) {
    StartResult r{false, -1, StartStep::None, 0};
    if (spec.argc == 0 || spec.argv[0][0] != '/' || env.timeout_ms < 0) {
        r.err = EINVAL;
        return r;
    }
    int pf[2];
    if (pipe2(pf, O_CLOEXEC) != 0) {
        r.err = errno;
        return r;
    }
    if (!above_stdio(&pf[0]) || !above_stdio(&pf[1])) {
        r.err = errno;
        close(pf[0]);
        close(pf[1]);
        return r;
    }
    const pid_t pid = fork();
    if (pid == 0) {
        close(pf[0]);
        child(spec, env, pf[1]);
    }
    const int fork_err = errno;
    close(pf[1]);
    if (pid < 0) {
        close(pf[0]);
        r.err = fork_err;
        return r;
    }

    uint8_t buf[2 * kReportSize];
    size_t n = 0;
    const int64_t end = now_ms() + env.timeout_ms;
    int err = 0;
    bool timeout = false;
    // Protocolo do cano: o filho escreve {None,0} logo antes do exec; se o exec falhar escreve
    // {Exec,errno}. Falha antes disso: {passo,errno}. Fim do cano depois de {None,0} = exec
    // feito. Fim do cano sem nada = o filho morreu antes (sinal, seccomp...).
    auto want = [&]() -> size_t {  // bytes que ainda faltam esperar
        if (n < kReportSize) return kReportSize - n;
        uint32_t first;
        memcpy(&first, buf, sizeof first);
        return first == 0 && n < sizeof buf ? sizeof buf - n : 0;
    };
    bool eof = false;
    while (want() > 0) {
        const int64_t left = end - now_ms();
        struct pollfd p = {pf[0], POLLIN, 0};
        const int pr = poll(&p, 1, left > 0 ? int(left) : 0);
        if (pr < 0) {
            if (errno == EINTR) continue;
            err = errno;
            break;
        }
        if (pr == 0) {
            timeout = true;
            break;
        }
        const ssize_t got = read(pf[0], buf + n, sizeof buf - n);
        if (got < 0) {
            if (errno == EINTR) continue;
            err = errno;
            break;
        }
        if (got == 0) {
            eof = true;
            break;
        }
        n += size_t(got);
    }
    close(pf[0]);

    uint32_t w[4] = {0, 0, 0, 0};
    memcpy(w, buf, n < sizeof w ? n : sizeof w);
    if (!timeout && err == 0 && eof && n == kReportSize && w[0] == 0) {  // so o aviso: exec feito
        r.ok = true;
        r.pid = pid;
        return r;
    }
    if (n >= kReportSize && w[0] != 0) {  // falha em algum passo
        r.step = w[0] <= uint32_t(StartStep::Exec) ? StartStep(w[0]) : StartStep::None;
        r.err = int(w[1]);
    } else if (n == sizeof buf) {  // o execve falhou
        r.step = StartStep::Exec;
        r.err = int(w[3]);
    } else {
        r.err = timeout ? ETIMEDOUT : (err != 0 ? err : EPROTO);
    }
    kill(pid, SIGKILL);
    while (waitpid(pid, nullptr, 0) < 0 && errno == EINTR) {}
    return r;
}
