// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "appserver.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
constexpr uint64_t kListenTag = 0xFFFFFFFFFFFFFFFFull;
constexpr size_t kMaxRecvFds = 4;
}  // namespace

bool peercred_uid(int fd, void*, uint32_t* uid) {
    struct ucred cr;
    socklen_t l = sizeof cr;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &l) != 0 || l != sizeof cr) return false;
    *uid = cr.uid;
    return true;
}

AppServer::AppServer(AppHandler* h)
    : h_(h), uidfn_(peercred_uid), uidctx_(nullptr), ep_(epoll_create1(EPOLL_CLOEXEC)), listen_(-1), n_(0), next_id_(1) {
    path_[0] = 0;
    memset(cl_, 0, sizeof cl_);
}

AppServer::~AppServer() { shutdown(); }

void AppServer::shutdown() {
    for (uint32_t i = 0; i < n_; i++) {
        if (cl_[i].fd >= 0) close(cl_[i].fd);
    }
    n_ = 0;
    if (listen_ >= 0) {
        close(listen_);
        listen_ = -1;
    }
    if (path_[0]) {
        (void)unlink(path_);
        path_[0] = 0;
    }
    if (ep_ >= 0) {
        close(ep_);
        ep_ = -1;
    }
}

bool AppServer::listen_on(const char* path) {
    if (ep_ < 0 || listen_ >= 0 || !path) return false;
    struct sockaddr_un sa;
    if (strlen(path) >= sizeof sa.sun_path || strlen(path) >= sizeof path_) return false;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path, strlen(path));
    (void)unlink(path);
    if (bind(fd, reinterpret_cast<struct sockaddr*>(&sa), sizeof sa) != 0 || chmod(path, 0666) != 0 || listen(fd, 16) != 0) {
        close(fd);
        return false;
    }
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN;
    ev.data.u64 = kListenTag;
    if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        (void)unlink(path);
        return false;
    }
    listen_ = fd;
    memcpy(path_, path, strlen(path) + 1);
    return true;
}

int AppServer::slot_of(ConnId c) const {
    for (uint32_t i = 0; i < n_; i++)
        if (cl_[i].id == c && !cl_[i].dead) return int(i);
    return -1;
}

bool AppServer::add_client(int fd) {
    if (fd < 0) return false;
    uint32_t uid = 0;
    if (ep_ < 0 || n_ == kServerMaxClients || !uidfn_(fd, uidctx_, &uid)) {
        close(fd);
        return false;
    }
    const int fl = fcntl(fd, F_GETFL, 0);
    Client& c = cl_[n_];
    c.fd = fd;
    c.id = next_id_;
    c.uid = uid;
    c.dead = false;
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN | EPOLLRDHUP;
    ev.data.u64 = next_id_;
    if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0 || epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        return false;
    }
    next_id_++;
    n_++;
    return true;
}

void AppServer::accept_all() {
    for (;;) {
        const int fd = accept4(listen_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) return;
        (void)add_client(fd);
    }
}

bool AppServer::send(ConnId c, const BgMsg& m) {
    const int s = slot_of(c);
    if (s < 0) return false;
    uint8_t buf[kBgMaxSize];
    size_t n = 0;
    if (!bg_encode(m, BgDir::ToClient, buf, sizeof buf, &n)) return false;
    if (::send(cl_[s].fd, buf, n, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(n)) return true;
    cl_[s].dead = true;  // sem fila: quem nao le perde a conexao
    return false;
}

void AppServer::drop(ConnId c) {
    const int s = slot_of(c);
    if (s >= 0) cl_[s].dead = true;
}

void AppServer::sweep() {
    for (uint32_t i = 0; i < n_;) {
        if (!cl_[i].dead) {
            i++;
            continue;
        }
        const ConnId id = cl_[i].id;
        (void)epoll_ctl(ep_, EPOLL_CTL_DEL, cl_[i].fd, nullptr);
        close(cl_[i].fd);
        cl_[i] = cl_[n_ - 1];
        n_--;
        memset(&cl_[n_], 0, sizeof cl_[n_]);
        h_->gone(id);  // pode chamar send/drop de outros; o laco recomeca neste indice
    }
}

void AppServer::read_client(int slot) {
    for (uint32_t k = 0; k < kServerRecvPerEvent; k++) {
        Client& c = cl_[slot];
        if (c.dead) return;
        uint8_t buf[kBgMaxSize + 1];
        union {
            char b[CMSG_SPACE(sizeof(int) * kMaxRecvFds)];
            struct cmsghdr align;
        } ctl;
        struct iovec iov = {buf, sizeof buf};
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = ctl.b;
        mh.msg_controllen = sizeof ctl.b;
        const ssize_t n = recvmsg(c.fd, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno != EAGAIN && errno != EWOULDBLOCK) c.dead = true;
            return;
        }
        uint32_t nfds = 0;
        for (struct cmsghdr* m = CMSG_FIRSTHDR(&mh); m; m = CMSG_NXTHDR(&mh, m)) {
            if (m->cmsg_level != SOL_SOCKET || m->cmsg_type != SCM_RIGHTS) continue;
            const size_t cnt = (m->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            const int* fds = reinterpret_cast<const int*>(CMSG_DATA(m));
            for (size_t i = 0; i < cnt; i++) {
                close(fds[i]);
                nfds++;
            }
        }
        if (n == 0) {
            c.dead = true;
            return;
        }
        BgMsg m;
        if ((mh.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) || n > ssize_t(kBgMaxSize) ||
            bg_decode(buf, size_t(n), nfds, BgDir::ToServer, &m) != BgDecodeError::Ok) {
            c.dead = true;
            return;
        }
        h_->message(c.id, c.uid, m);  // pode fechar conexoes (dead) mas nunca mexe no vetor
    }
}

int AppServer::poll(int timeout_ms) {
    if (ep_ < 0) return 0;
    struct epoll_event evs[16];
    const int ne = epoll_wait(ep_, evs, 16, timeout_ms);
    int handled = 0;
    for (int i = 0; i < ne; i++) {
        handled++;
        if (evs[i].data.u64 == kListenTag) {
            accept_all();
            continue;
        }
        const int s = slot_of(ConnId(evs[i].data.u64));
        if (s < 0) continue;
        read_client(s);
        if (evs[i].events & (EPOLLRDHUP | EPOLLHUP | EPOLLERR)) {
            const int s2 = slot_of(ConnId(evs[i].data.u64));
            if (s2 >= 0) cl_[s2].dead = true;
        }
        sweep();
    }
    sweep();
    return handled;
}
