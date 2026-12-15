// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// ddsdemo [<segundos> [<socket>]]. Padrao: 20 s em /dev/socket/dds. 0 segundos = ate Ctrl+C.
#include "demo.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile sig_atomic_t g_stop = 0;
static void on_stop(int) { g_stop = 1; }

int main(int argc, char** argv) {
    if (argc > 3) {
        fprintf(stderr, "uso: ddsdemo [<segundos> [<socket>]]\n");
        return 2;
    }
    char* end = nullptr;
    const long secs = argc > 1 ? strtol(argv[1], &end, 10) : 20;
    if (argc > 1 && (!argv[1][0] || *end || secs < 0 || secs > 86400)) {
        fprintf(stderr, "uso: ddsdemo [<segundos> [<socket>]]\n");
        return 2;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_stop;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
    return run_demo(argc > 2 ? argv[2] : "/dev/socket/dds", int(secs), &g_stop, 2);
}
