// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// appsd de mentira para o teste de ponta a ponta e para o devhost: responde LIST (N apps de uid 10000+i)
// e OPEN (anota o uid no pipe). Nao e o appsd: so fala o bastante para o launcher funcionar.
#pragma once
#include "applink.h"

#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

// appsd de mentira: ate 2 conexoes em sequencia; N apps (10000 + i); OPEN anotado no pipe.
static inline void fake_appsd(const char* path, int n_apps, int pipe_w) {
    const int ls = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    snprintf(sa.sun_path, sizeof sa.sun_path, "%s", path);
    unlink(path);
    if (bind(ls, reinterpret_cast<struct sockaddr*>(&sa), sizeof sa) != 0 || listen(ls, 4) != 0) _exit(1);
    for (;;) {
        const int fd = accept(ls, nullptr, nullptr);
        if (fd < 0) _exit(0);
        for (;;) {
            uint8_t b[kBgMaxSize + 16];
            const ssize_t r = recv(fd, b, sizeof b, 0);
            BgMsg q;
            if (r <= 0 || bg_decode(b, size_t(r), 0, BgDir::ToServer, &q) != BgDecodeError::Ok) break;
            BgMsg a;
            memset(&a, 0, sizeof a);
            if (q.type == kBgList) {
                a.type = kBgListResult;
                const uint32_t next = q.uid < 10000 ? 10000 : q.uid + 1;
                if (next < 10000 + uint32_t(n_apps)) {
                    a.uid = next;
                    snprintf(a.name, sizeof a.name, "App %u", unsigned(next - 10000));
                }
            } else if (q.type == kBgOpen) {
                uint32_t u = q.uid;
                if (write(pipe_w, &u, 4) != 4) _exit(2);
                a.type = kBgOpenResult;
                a.uid = q.uid;
                a.code = kOpenOk;
            } else break;
            size_t n = 0;
            uint8_t o[kBgMaxSize];
            if (bg_encode(a, BgDir::ToClient, o, sizeof o, &n)) send(fd, o, n, MSG_NOSIGNAL);
        }
        close(fd);
    }
}
