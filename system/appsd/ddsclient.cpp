// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "ddsclient.h"

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

void DdsClient::close_fd() {
    if (fd_ >= 0) {
        close(fd_);
        fd_ = -1;
    }
}

bool DdsClient::connect_to(const char* path) {
    if (fd_ >= 0) return true;
    struct sockaddr_un sa;
    if (!path || strlen(path) >= sizeof sa.sun_path) return false;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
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

bool DdsClient::send_msg(const Msg& m) {
    uint8_t buf[kMsgMaxSize];
    size_t n = 0;
    if (fd_ < 0 || !msg_encode(Chan::Ctl, m, Dir::ToServer, buf, sizeof buf, &n)) return false;
    if (::send(fd_, buf, n, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(n)) return true;
    close_fd();  // sem fila: quem nao consegue mandar reconecta
    return false;
}

bool DdsClient::send_plan(const PlanOut& p) {
    if (p.n == 0) return true;
    if (p.n > kPlanTxnMax) return false;
    const bool txn = p.n > 1;
    Msg m;
    memset(&m, 0, sizeof m);
    if (txn) {
        m.type = kCtlBegin;
        if (!send_msg(m)) return false;
    }
    for (uint32_t i = 0; i < p.n; i++) {
        memset(&m, 0, sizeof m);
        m.type = p.cmd[i].op == kPlanForeground ? kCtlForeground : kCtlBackground;
        m.v[0] = p.cmd[i].win;
        if (!send_msg(m)) return false;
    }
    if (txn) {
        memset(&m, 0, sizeof m);
        m.type = kCtlEnd;
        if (!send_msg(m)) return false;
    }
    return true;
}

bool DdsClient::read_all(MsgFn fn, void* ctx) {
    for (int k = 0; k < 64 && fd_ >= 0; k++) {
        uint8_t buf[kMsgMaxSize + 1];
        union {
            char b[CMSG_SPACE(sizeof(int) * 4)];
            struct cmsghdr align;
        } ctl;
        struct iovec iov = {buf, sizeof buf};
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = ctl.b;
        mh.msg_controllen = sizeof ctl.b;
        const ssize_t n = recvmsg(fd_, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return true;
            close_fd();
            return false;
        }
        uint32_t nfds = 0;  // este canal nao leva descritor: fecha todos
        for (struct cmsghdr* c = CMSG_FIRSTHDR(&mh); c; c = CMSG_NXTHDR(&mh, c)) {
            if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
            const size_t cnt = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            const int* fds = reinterpret_cast<const int*>(CMSG_DATA(c));
            for (size_t i = 0; i < cnt; i++) {
                close(fds[i]);
                nfds++;
            }
        }
        if (n == 0) {  // o DDS fechou
            close_fd();
            return false;
        }
        Msg m;
        if ((mh.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) || n > ssize_t(kMsgMaxSize) ||
            msg_decode(Chan::Ctl, buf, size_t(n), nfds, Dir::ToClient, &m) != DecodeError::Ok) {
            close_fd();
            return false;
        }
        fn(ctx, m);
    }
    return fd_ >= 0;
}
