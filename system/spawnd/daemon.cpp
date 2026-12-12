// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "daemon.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace {

int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}

// Entrega o fim dos apps que terminaram. Sem appsd conectado o notify_exited so libera o uid.
void deliver_exits(AppBackend& be, SpawnServer& srv) {
    AppExit x;
    while (be.next_exit(&x)) (void)srv.notify_exited(x.uid, x.how, x.value);
}

void on_child(int) {}

}  // namespace

bool daemon_parse_args(int argc, char** argv, DaemonConfig* cfg) {
    if (argc != 4 || !argv || !cfg) return false;
    for (int i = 1; i < 4; i++)
        if (!argv[i] || !argv[i][0]) return false;
    cfg->root = argv[1];
    cfg->cgroup_base = argv[2];
    cfg->socket_path = argv[3];
    return true;
}

int daemon_run(const DaemonConfig& cfg, CgroupDriver* cg, ChildOps* ops, const volatile sig_atomic_t* stop) {
    if (!cfg.root || !cfg.cgroup_base || !cfg.socket_path || !cg || !ops || !stop) {
        fprintf(stderr, "spawnd: configuracao incompleta\n");
        return 1;
    }
    if (!launch_valid_base(cfg.root) || !launch_valid_base(cfg.cgroup_base) || strcmp(cfg.cgroup_base, "/") == 0) {
        fprintf(stderr, "spawnd: root ou base do cgroup fora das regras\n");
        return 1;
    }
    uint64_t mem_total = 0;
    if (!read_mem_total(cfg.meminfo ? cfg.meminfo : "/proc/meminfo", &mem_total) || mem_total < kMemTotalMin ||
        mem_total > kMemTotalMax) {
        fprintf(stderr, "spawnd: MemTotal ilegivel ou fora da faixa\n");
        return 1;
    }

    SweepResult sw;
    if (!sweep_stale_cgroups(cfg.cgroup_base, *cg, cfg.sweep_timeout_ms, &sw))
        fprintf(stderr, "spawnd: nao deu para olhar %s; os spawns vao falhar com 3 ate o init preparar a base\n", cfg.cgroup_base);
    else if (sw.found)
        fprintf(stderr, "spawnd: pastas velhas de cgroup: %u achadas, %u removidas, %u ficaram\n", unsigned(sw.found),
                unsigned(sw.removed), unsigned(sw.failed));

    AppBackend be(cfg.root, cfg.cgroup_base, mem_total, cg, ops);
    SpawnServer srv(&be);
    if (cfg.uid_fn) srv.set_uid_fn(cfg.uid_fn, cfg.uid_ctx);
    if (!srv.listen_on(cfg.socket_path, cfg.appsd_uid)) {
        fprintf(stderr, "spawnd: nao abriu o socket %s\n", cfg.socket_path);
        return 1;
    }

    // Dorme de verdade: SIGCHLD (fim de um app) e os sinais de parada ficam bloqueados e so
    // chegam dentro do epoll_pwait, que os libera de forma atomica. Sinal que chega fora da
    // espera fica pendente e a proxima espera volta na hora. Os filhos desfazem isso antes do
    // exec (spawnapp.cpp).
    struct sigaction chld_old;
    sigset_t blocked, orig, wait_mask;
    sigemptyset(&blocked);
    sigaddset(&blocked, SIGCHLD);
    sigaddset(&blocked, SIGTERM);
    sigaddset(&blocked, SIGINT);
    struct sigaction chld;
    memset(&chld, 0, sizeof chld);
    chld.sa_handler = on_child;  // so para o epoll_pwait voltar com EINTR
    sigemptyset(&chld.sa_mask);
    sigaction(SIGCHLD, &chld, &chld_old);
    sigprocmask(SIG_BLOCK, &blocked, &orig);  // orig: a mascara de quem nos iniciou
    // O init bloqueia SIGCHLD para si e os filhos herdam: na espera estes tres precisam estar
    // liberados, qualquer que seja a mascara herdada, senao o sinal nunca chega.
    wait_mask = orig;
    sigdelset(&wait_mask, SIGCHLD);
    sigdelset(&wait_mask, SIGTERM);
    sigdelset(&wait_mask, SIGINT);
    while (!*stop) {
        (void)srv.poll(cfg.poll_ms, &wait_mask);
        deliver_exits(be, srv);
    }
    sigprocmask(SIG_SETMASK, &orig, nullptr);
    sigaction(SIGCHLD, &chld_old, nullptr);

    // parada: sem app sem dono
    be.kill_all();
    const int64_t end = now_ms() + cfg.stop_timeout_ms;
    for (;;) {
        deliver_exits(be, srv);
        if (be.running() == 0 || now_ms() >= end) break;
        const struct timespec t = {0, 10 * 1000000};
        nanosleep(&t, nullptr);
    }
    if (be.running() != 0)
        fprintf(stderr, "spawnd: %u apps nao morreram em %d ms\n", unsigned(be.running()), cfg.stop_timeout_ms);
    srv.shutdown();
    return 0;
}
