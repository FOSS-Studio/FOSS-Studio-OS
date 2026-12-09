// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// spawnd <root> <cgroup_base> <socket>. O resto esta em daemon.cpp.
#include "child_real.h"
#include "daemon.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>

static volatile sig_atomic_t g_stop = 0;
static void on_stop(int) { g_stop = 1; }

int main(int argc, char** argv) {
    DaemonConfig cfg;
    if (!daemon_parse_args(argc, argv, &cfg)) {
        fprintf(stderr, "uso: spawnd <root> <cgroup_base> <socket>\n");
        return 2;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_stop;  // sem SA_RESTART: o poll acorda
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);

    RealCgroupDriver cg;
    RealChildOps ops;
    return daemon_run(cfg, &cg, &ops, &g_stop);
}
