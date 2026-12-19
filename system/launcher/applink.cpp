// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "applink.h"

#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

namespace {
int64_t now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}
}  // namespace

AppsdLink::AppsdLink() : fd_(-1), have_open_(false), open_uid_(0), open_code_(0) {}
AppsdLink::~AppsdLink() { close_link(); }

void AppsdLink::close_link() {
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    have_open_ = false;
}

bool AppsdLink::adopt(int fd) {
    close_link();
    fd_ = fd;
    return fd >= 0;
}

bool AppsdLink::connect_to(const char* path) {
    close_link();
    struct sockaddr_un sa;
    if (!path || strlen(path) >= sizeof sa.sun_path) return false;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path, strlen(path));
    if (connect(fd, reinterpret_cast<struct sockaddr*>(&sa), sizeof sa) != 0) {
        close(fd);
        return false;
    }
    fd_ = fd;
    return true;
}

void AppsdLink::stash(const BgMsg& m) {
    if (m.type == kBgOpenResult) {  // o mais novo vale
        have_open_ = true;
        open_uid_ = m.uid;
        open_code_ = m.code;
    }
}

// 1 = mensagem, 0 = nada no prazo, -1 = conexao acabou, -3 = mensagem invalida
int AppsdLink::recv_one(BgMsg* m, int timeout_ms) {
    if (fd_ < 0) return kLinkClosed;
    struct pollfd p = {fd_, POLLIN, 0};
    const int r = poll(&p, 1, timeout_ms);
    if (r < 0) return errno == EINTR ? 0 : kLinkClosed;
    if (r == 0) return 0;
    uint8_t buf[kBgMaxSize + 16];
    const ssize_t n = recv(fd_, buf, sizeof buf, MSG_DONTWAIT);
    if (n < 0) return (errno == EAGAIN || errno == EINTR) ? 0 : kLinkClosed;
    if (n == 0) return kLinkClosed;
    if (size_t(n) > kBgMaxSize) return kLinkProtocol;
    return bg_decode(buf, size_t(n), 0, BgDir::ToClient, m) == BgDecodeError::Ok ? 1 : kLinkProtocol;
}

static bool send_msg(int fd, const BgMsg& m) {
    uint8_t b[kBgMaxSize];
    size_t n = 0;
    return bg_encode(m, BgDir::ToServer, b, sizeof b, &n) && send(fd, b, n, MSG_NOSIGNAL) == ssize_t(n);
}

int AppsdLink::list(AppEntry* out, size_t cap, size_t* n, int timeout_ms) {
    *n = 0;
    if (fd_ < 0) return kLinkClosed;
    uint32_t after = 0;
    int rc = kLinkOk;
    while (*n < cap) {
        BgMsg q;
        memset(&q, 0, sizeof q);
        q.type = kBgList;
        q.uid = after;
        if (!send_msg(fd_, q)) { rc = kLinkClosed; break; }
        const int64_t end = now_ms() + timeout_ms;
        BgMsg r;
        bool got = false;
        while (!got) {
            const int64_t left = end - now_ms();
            const int k = recv_one(&r, left > 0 ? int(left) : 0);
            if (k == 1 && r.type == kBgListResult) got = true;
            else if (k == 1) stash(r);  // OPEN_RESULT no meio: guarda
            else if (k == 0) {
                if (now_ms() >= end) { rc = kLinkTimeout; break; }
            } else { rc = k; break; }
        }
        if (rc != kLinkOk) break;
        if (r.uid == 0) break;                    // fim
        if (r.uid <= after) { rc = kLinkProtocol; break; }  // nao avancou: nao entra em laco
        out[*n].uid = r.uid;
        memcpy(out[*n].name, r.name, sizeof out[*n].name);
        (*n)++;
        after = r.uid;
    }
    if (rc != kLinkOk) {
        *n = 0;
        close_link();
    }
    return rc;
}

bool AppsdLink::send_open(uint32_t uid) {
    if (fd_ < 0) return false;
    BgMsg q;
    memset(&q, 0, sizeof q);
    q.type = kBgOpen;
    q.uid = uid;
    if (send_msg(fd_, q)) return true;
    close_link();
    return false;
}

bool AppsdLink::pump() {
    for (int i = 0; i < 16 && fd_ >= 0; i++) {  // sem esperar; limite para nao prender o laco
        BgMsg m;
        const int k = recv_one(&m, 0);
        if (k == 1) { stash(m); continue; }
        if (k == 0) return true;
        close_link();
        return false;
    }
    return fd_ >= 0;
}

bool AppsdLink::take_open_result(uint32_t* uid, uint32_t* code) {
    if (!have_open_) return false;
    have_open_ = false;
    *uid = open_uid_;
    *code = open_code_;
    return true;
}
