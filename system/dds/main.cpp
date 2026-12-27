// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// dds <fb> <socket> <ctl_socket> [<arquivo_de_uids>]. O resto esta em ddsd.cpp.
#include "ddsd.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

static volatile sig_atomic_t g_stop = 0;
static void on_stop(int) { g_stop = 1; }

#ifndef DDS_GL
// Com "fsos.gl=1" na linha do kernel e o Mesa na imagem (/system/gl), troca para o dds compilado com GL.
// Qualquer falha segue aqui mesmo, na CPU.
static void try_gl(char** argv) {
    char line[2048] = {0};
    FILE* f = fopen("/proc/cmdline", "r");
    if (!f) return;
    const size_t n = fread(line, 1, sizeof line - 1, f);
    fclose(f);
    if (n == 0 || !strstr(line, "fsos.gl=1") || access("/system/gl/dds", X_OK) != 0) return;
    setenv("__EGL_VENDOR_LIBRARY_FILENAMES", "/system/gl/mesa.json", 1);
    setenv("LIBGL_DRIVERS_PATH", "/system/gl/lib/dri", 1);
    setenv("GBM_BACKENDS_PATH", "/system/gl/lib/gbm", 1);
    setenv("MESA_SHADER_CACHE_DISABLE", "true", 1);
    char* args[16] = {const_cast<char*>("/system/gl/ld.so"), const_cast<char*>("--library-path"),
                      const_cast<char*>("/system/gl/lib"), const_cast<char*>("/system/gl/dds")};
    int k = 4;
    for (int i = 1; argv[i] && k < 15; i++) args[k++] = argv[i];
    args[k] = nullptr;
    execv(args[0], args);
    perror("dds: nao troquei para o dds com GL");
}
#endif

int main(int argc, char** argv) {
#ifndef DDS_GL
    try_gl(argv);
#endif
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
