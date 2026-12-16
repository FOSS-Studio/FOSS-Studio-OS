// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// inputd [<dir_de_dispositivos> [<socket_do_dds>]]  (padroes: /dev/input /dev/socket/dds-input)
#include "inputd.h"

#include <stdio.h>
#include <signal.h>
#include <string.h>

static volatile sig_atomic_t g_stop = 0;
static void on_signal(int) { g_stop = 1; }

int main(int argc, char** argv) {
    InputdConfig cfg;
    if (!inputd_parse_args(argc, argv, &cfg)) {
        fprintf(stderr, "uso: inputd [<dir_de_dispositivos> [<socket_do_dds>]]\n");
        return 2;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
    return inputd_run(cfg, &g_stop);
}
