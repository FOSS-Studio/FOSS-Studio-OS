// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "instctl.h"

#include "msg.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {

__attribute__((format(printf, 2, 3))) void say(int fd, const char* fmt, ...) {
    char l[400];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(l, sizeof l, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n > int(sizeof l) - 1) n = int(sizeof l) - 1;
    const ssize_t w = write(fd, l, size_t(n));
    (void)w;
}

const char* code_name(uint32_t c) {
    switch (c) {
    case kInstOk: return "feito";
    case kInstDenied: return "negado";
    case kInstBusy: return "ocupado";
    case kInstBadRequest: return "pedido invalido";
    case kInstFailed: return "recusado";
    case kInstInternal: return "erro interno do installd";
    default: return "desconhecido";
    }
}

// Conecta, manda o pedido (com fd se for INSTALL) e espera o resultado.
int talk(const char* sock, const InstMsg& req, int fd, int out_fd, int err_fd, int timeout_ms) {
    uint8_t b[kInstMaxSize];
    size_t n = 0;
    if (!inst_encode(req, InstDir::ToServer, b, sizeof b, &n)) {
        say(err_fd, "instctl: pedido invalido\n");
        return kInstctlUsage;
    }
    const int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (s < 0) {
        say(err_fd, "instctl: socket: %s\n", strerror(errno));
        return kInstctlNoLink;
    }
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(sock) >= sizeof a.sun_path) {
        close(s);
        say(err_fd, "instctl: caminho do socket longo demais\n");
        return kInstctlUsage;
    }
    memcpy(a.sun_path, sock, strlen(sock));
    if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0) {
        say(err_fd, "instctl: nao conectei em %s: %s\n", sock, strerror(errno));
        close(s);
        return kInstctlNoLink;
    }
    struct iovec iov = {b, n};
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    alignas(struct cmsghdr) char ctl[CMSG_SPACE(sizeof(int))];
    if (fd >= 0) {
        memset(ctl, 0, sizeof ctl);
        mh.msg_control = ctl;
        mh.msg_controllen = sizeof ctl;
        struct cmsghdr* c = CMSG_FIRSTHDR(&mh);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(c), &fd, sizeof fd);
    }
    if (sendmsg(s, &mh, MSG_NOSIGNAL) != ssize_t(n)) {
        say(err_fd, "instctl: envio: %s\n", strerror(errno));
        close(s);
        return kInstctlNoLink;
    }
    struct pollfd p = {s, POLLIN, 0};
    int pr;
    do pr = poll(&p, 1, timeout_ms);
    while (pr < 0 && errno == EINTR);
    if (pr == 0) {
        say(err_fd, "instctl: o installd nao respondeu a tempo\n");
        close(s);
        return kInstctlNoLink;
    }
    uint8_t rb[kInstMaxSize + 1];
    const ssize_t r = pr < 0 ? -1 : recv(s, rb, sizeof rb, 0);
    const int rerr = errno;
    close(s);
    if (r < 0) {
        say(err_fd, "instctl: erro ao ler a resposta: %s\n", strerror(rerr));
        return kInstctlNoLink;
    }
    if (r == 0) {
        say(err_fd, "instctl: o installd fechou a conexao sem responder\n");
        return kInstctlNoLink;
    }
    InstMsg res;
    if (inst_decode(rb, size_t(r), 0, InstDir::ToClient, &res) != InstDecodeError::Ok) {
        say(err_fd, "instctl: resposta invalida do installd (%d bytes)\n", int(r));
        return kInstctlNoLink;
    }
    if (res.code == kInstOk) {
        if (req.type == kInstInstall) say(out_fd, "%s (uid %u%s)\n", res.text, unsigned(res.uid), res.updated ? ", atualizado" : "");
        else say(out_fd, "%s\n", res.text);
        return kInstctlOk;
    }
    say(err_fd, "instctl: %s: %s\n", code_name(res.code), res.text);
    return kInstctlRefused;
}

}  // namespace

int instctl_run(int argc, char** argv, int out_fd, int err_fd, int timeout_ms) {
    const char* sock = kInstctlDefaultSocket;
    int i = 1;
    if (i + 1 < argc && strcmp(argv[i], "-s") == 0) {
        sock = argv[i + 1];
        i += 2;
    }
    const char* usage = "uso: instctl [-s SOCKET] install ARQUIVO.app [--downgrade] | remove ID [--keep-data]\n";
    if (i >= argc) {
        say(err_fd, "%s", usage);
        return kInstctlUsage;
    }
    const char* cmd = argv[i++];
    InstMsg req;
    memset(&req, 0, sizeof req);
    if (strcmp(cmd, "install") == 0) {
        if (i >= argc) {
            say(err_fd, "%s", usage);
            return kInstctlUsage;
        }
        const char* path = argv[i++];
        for (; i < argc; i++) {
            if (strcmp(argv[i], "--downgrade") == 0) req.flags |= kInstFlagDowngrade;
            else {
                say(err_fd, "%s", usage);
                return kInstctlUsage;
            }
        }
        req.type = kInstInstall;
        const int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            say(err_fd, "instctl: nao abri %s: %s\n", path, strerror(errno));
            return kInstctlUsage;
        }
        const int rc = talk(sock, req, fd, out_fd, err_fd, timeout_ms);
        close(fd);
        return rc;
    }
    if (strcmp(cmd, "remove") == 0) {
        if (i >= argc) {
            say(err_fd, "%s", usage);
            return kInstctlUsage;
        }
        const char* id = argv[i++];
        for (; i < argc; i++) {
            if (strcmp(argv[i], "--keep-data") == 0) req.flags |= kInstFlagKeepData;
            else {
                say(err_fd, "%s", usage);
                return kInstctlUsage;
            }
        }
        req.type = kInstRemove;
        if (strlen(id) >= kInstIdField) {
            say(err_fd, "instctl: id longo demais\n");
            return kInstctlUsage;
        }
        memcpy(req.id, id, strlen(id));
        return talk(sock, req, -1, out_fd, err_fd, timeout_ms);
    }
    say(err_fd, "%s", usage);
    return kInstctlUsage;
}
