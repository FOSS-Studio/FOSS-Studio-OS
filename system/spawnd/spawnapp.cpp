// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "spawnapp.h"

#include "cgroup.h"
#include "msg.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <string.h>
#include <unistd.h>

int RealCgroupDriver::create(const char* dir, const AppLimits& limits) { return cg_create(dir, limits); }
int RealCgroupDriver::kill(const char* dir) { return cg_kill(dir); }
int RealCgroupDriver::remove(const char* dir) { return cg_remove(dir); }
int RealCgroupDriver::set_state(const char* dir, uint64_t mem_total, uint32_t state) {
    return cg_set_state(dir, mem_total, state);
}

namespace {

constexpr int kReapTimeoutMs = 1000;
constexpr int kStepMs = 10;

// O spawnd bloqueia e ignora sinais para si; o app nao herda nada disso (a disposicao
// "ignorar" e a mascara sobrevivem ao exec).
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

int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

void nap() {
    const struct timespec t = {0, kStepMs * 1000000};
    nanosleep(&t, nullptr);
}

// Remove a pasta, insistindo enquanto houver processo dentro. 0 se ela nao existe mais.
int remove_when_empty(CgroupDriver& cg, const char* dir, int timeout_ms) {
    const int64_t end = now_ms() + timeout_ms;
    for (;;) {
        const int e = cg.remove(dir);
        if (e == 0 || e == ENOENT) return 0;
        if (e != EBUSY || now_ms() >= end) return e;
        nap();
    }
}

// Recolhe o filho morto, com prazo: o spawnd nao tem CAP_KILL, entao se o cgroup.kill
// falhar o filho que ja trocou de uid pode continuar vivo, e o spawnd nao pode travar.
void reap(pid_t pid) {
    const int64_t end = now_ms() + kReapTimeoutMs;
    for (;;) {
        const pid_t w = waitpid(pid, nullptr, WNOHANG);
        if (w == pid || (w < 0 && errno != EINTR)) return;
        if (now_ms() >= end) return;
        nap();
    }
}

// Leva fd para 3 ou mais (child_run exige, e 0, 1 e 2 viram /dev/null no filho).
bool above_stdio(int* fd) {
    if (*fd >= 3) return true;
    const int n = fcntl(*fd, F_DUPFD_CLOEXEC, 3);
    if (n < 0) return false;
    close(*fd);
    *fd = n;
    return true;
}

// Le o aviso do filho ate o fim do cano ou 8 bytes, com prazo.
SpawnWhy wait_report(int fd, int timeout_ms, ChildStep* step, int* err) {
    uint8_t buf[kChildReportSize];
    size_t n = 0;
    const int64_t end = now_ms() + timeout_ms;
    while (n < sizeof buf) {
        const int64_t left = end - now_ms();
        struct pollfd p = {fd, POLLIN, 0};
        const int r = poll(&p, 1, left > 0 ? int(left) : 0);
        if (r < 0) {
            if (errno == EINTR) continue;
            *err = errno;
            return SpawnWhy::ReadError;
        }
        if (r == 0) {
            *err = ETIMEDOUT;
            return SpawnWhy::Timeout;
        }
        const ssize_t got = read(fd, buf + n, sizeof buf - n);
        if (got < 0) {
            if (errno == EINTR) continue;
            *err = errno;
            return SpawnWhy::ReadError;
        }
        if (got == 0) break;
        n += size_t(got);
    }
    switch (child_report_decode(buf, n, step, err)) {
        case ReportKind::ExecOk: return SpawnWhy::Ok;
        case ReportKind::Failed: return SpawnWhy::Child;
        default: return SpawnWhy::Garbled;
    }
}

SpawnOutcome failed(SpawnWhy why, int err, ChildStep step = ChildStep::Args) {
    return SpawnOutcome{kSpFailed, -1, why, step, err};
}

}  // namespace

int cg_remove_when_empty(CgroupDriver& cg, const char* dir, int timeout_ms) {
    return remove_when_empty(cg, dir, timeout_ms);
}

SpawnOutcome spawn_app(SpawnEnv& env, const LaunchPlan& plan) {
    if (!env.cg || !env.ops || env.stale_timeout_ms < 0 || env.exec_timeout_ms < 0)
        return failed(SpawnWhy::Args, EINVAL);
    CgroupDriver& cg = *env.cg;

    int e = cg.create(plan.cgroup, plan.limits);
    if (e == EEXIST) {
        cg.kill(plan.cgroup);  // se falhar, o remove abaixo diz se a pasta esta vazia
        e = remove_when_empty(cg, plan.cgroup, env.stale_timeout_ms);
        if (e == 0) e = cg.create(plan.cgroup, plan.limits);
        if (e != 0) return failed(SpawnWhy::StaleCgroup, e);
    }
    if (e != 0) return failed(SpawnWhy::Cgroup, e);

    int pf[2];
    if (pipe2(pf, O_CLOEXEC) != 0) {
        e = errno;
        remove_when_empty(cg, plan.cgroup, env.stale_timeout_ms);
        return failed(SpawnWhy::Pipe, e);
    }
    if (!above_stdio(&pf[0]) || !above_stdio(&pf[1])) {
        e = errno;
        close(pf[0]);
        close(pf[1]);
        remove_when_empty(cg, plan.cgroup, env.stale_timeout_ms);
        return failed(SpawnWhy::Pipe, e);
    }

    const pid_t pid = fork();
    if (pid == 0) {
        close(pf[0]);
        reset_signals();
        child_run(*env.ops, plan, pf[1]);
        _exit(127);  // o exec real nao volta
    }
    const int fork_err = errno;
    close(pf[1]);
    if (pid < 0) {
        close(pf[0]);
        remove_when_empty(cg, plan.cgroup, env.stale_timeout_ms);
        return failed(SpawnWhy::Fork, fork_err);
    }

    ChildStep step = ChildStep::Args;
    int err = 0;
    const SpawnWhy why = wait_report(pf[0], env.exec_timeout_ms, &step, &err);
    close(pf[0]);
    if (why == SpawnWhy::Ok) return SpawnOutcome{kSpOk, pid, why, step, 0};

    cg.kill(plan.cgroup);  // pega o filho que ja entrou no cgroup, com qualquer uid
    ::kill(pid, SIGKILL);  // pega o filho que ainda nao entrou, ainda com o nosso uid
    reap(pid);
    remove_when_empty(cg, plan.cgroup, env.stale_timeout_ms);
    return failed(why, err, step);
}
