// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// dds <fb> <socket> <ctl_socket> [<arquivo_de_uids>]. O resto esta em ddsd.cpp.
#include "ddsd.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>

static volatile sig_atomic_t g_stop = 0;
static void on_stop(int) { g_stop = 1; }

int main(int argc, char** argv) {
    DdsConfig cfg;
    const char *fb_path = nullptr, *uids_path = nullptr;
    if (!dds_parse_args(argc, argv, &fb_path, &cfg, &uids_path)) {
        fprintf(stderr, "uso: dds <fb> <socket> <ctl_socket> [<arquivo_de_uids>]\n");
        return 2;
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_stop;  // sem SA_RESTART: o epoll_wait acorda
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, nullptr);
    sigaction(SIGINT, &sa, nullptr);
    signal(SIGPIPE, SIG_IGN);
    return dds_run(fb_path, cfg, uids_path, &g_stop);
}
