// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "appctl.h"

#include "msg.h"

#include <errno.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

const char* appctl_code_name(uint32_t code) {
    switch (code) {
        case kOpenOk: return "aberto";
        case kOpenDenied: return "negado (quem pede nao pode abrir apps)";
        case kOpenBadUid: return "uid fora da faixa de apps (10000 a 19999)";
        case kOpenNotInstalled: return "app nao instalado";
        case kOpenFailed: return "o processo do app nao foi criado";
        default: return "desconhecido";
    }
}

namespace {

__attribute__((format(printf, 2, 3))) void say(int fd, const char* fmt, ...) {
    char l[200];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(l, sizeof l, fmt, ap);
    va_end(ap);
    if (n > 0) {
        const ssize_t w = write(fd, l, size_t(n < int(sizeof l) ? n : int(sizeof l) - 1));
        (void)w;
    }
}

// So digitos (sem sinal nem espaco) e cabe em 32 bits.
bool parse_uid(const char* s, uint32_t* out) {
    if (!s || !*s) return false;
    uint64_t v = 0;
    for (const char* p = s; *p; p++) {
        if (*p < '0' || *p > '9') return false;
        v = v * 10 + uint64_t(*p - '0');
        if (v > 0xFFFFFFFFull) return false;
    }
    *out = uint32_t(v);
    return true;
}

}  // namespace

int appctl_run(int argc, char** argv, int out_fd, int err_fd, int timeout_ms) {
    const char* sock = kAppctlDefaultSocket;
    int i = 1;
    if (i + 1 < argc && strcmp(argv[i], "-s") == 0) {
        sock = argv[i + 1];
        i += 2;
    }
    uint32_t uid = 0;
    if (argc - i != 2 || strcmp(argv[i], "open") != 0 || !parse_uid(argv[i + 1], &uid) || !*sock) {
        say(err_fd, "uso: appctl [-s socket] open <uid>\n");
        return kAppctlUsage;
    }

    struct sockaddr_un sa;
    if (strlen(sock) >= sizeof sa.sun_path) {
        say(err_fd, "appctl: caminho do socket longo demais\n");
        return kAppctlUsage;
    }
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        say(err_fd, "appctl: socket: %s\n", strerror(errno));
        return kAppctlNoLink;
    }
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, sock, strlen(sock));
    if (connect(fd, reinterpret_cast<struct sockaddr*>(&sa), sizeof sa) != 0) {
        say(err_fd, "appctl: nao conectou no appsd: %s\n", strerror(errno));
        close(fd);
        return kAppctlNoLink;
    }

    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = kBgOpen;
    m.uid = uid;
    uint8_t buf[kBgMaxSize + 1];
    size_t n = 0;
    if (!bg_encode(m, BgDir::ToServer, buf, sizeof buf, &n) || send(fd, buf, n, MSG_NOSIGNAL) != ssize_t(n)) {
        say(err_fd, "appctl: nao deu para enviar o pedido\n");
        close(fd);
        return kAppctlNoLink;
    }

    struct pollfd p = {fd, POLLIN, 0};
    int pr;
    do pr = poll(&p, 1, timeout_ms);
    while (pr < 0 && errno == EINTR);
    if (pr <= 0) {
        say(err_fd, "appctl: o appsd nao respondeu a tempo\n");
        close(fd);
        return kAppctlNoLink;
    }
    const ssize_t r = recv(fd, buf, sizeof buf, 0);
    close(fd);
    BgMsg res;
    if (r <= 0 || r > ssize_t(kBgMaxSize) ||
        bg_decode(buf, size_t(r), 0, BgDir::ToClient, &res) != BgDecodeError::Ok || res.type != kBgOpenResult || res.uid != uid) {
        say(err_fd, "appctl: o appsd fechou a conexao ou respondeu algo invalido\n");
        return kAppctlNoLink;
    }
    if (res.code == kOpenOk) {
        say(out_fd, "uid %u: %s\n", unsigned(uid), appctl_code_name(res.code));
        return kAppctlOk;
    }
    say(err_fd, "uid %u: %s\n", unsigned(uid), appctl_code_name(res.code));
    return kAppctlRefused;
}
