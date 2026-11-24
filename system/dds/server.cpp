// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "server.h"

#include "memfd_alloc.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

namespace {
constexpr uint32_t kListenTag = 0xFFFFFFFFu;
constexpr size_t kMaxRecvFds = 4;
}  // namespace

bool peercred_uid(int fd, void*, uint32_t* uid) {
    struct ucred cr;
    socklen_t l = sizeof cr;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &l) != 0 || l != sizeof cr) return false;
    *uid = cr.uid;
    return true;
}

uint64_t monotonic_ns() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

Server::Server(Core& core, ActionSink* sink)
    : core_(core), sink_(sink), uidfn_(peercred_uid), uidctx_(nullptr), clock_(monotonic_ns),
      ep_(epoll_create1(EPOLL_CLOEXEC)), listen_(-1), nclients_(0), slow_drops_(0) {
    path_[0] = 0;
    memset(cl_, 0, sizeof cl_);
}

Server::~Server() { shutdown(); }

void Server::shutdown() {
    for (uint32_t c = 0; c < kMaxConns; c++)
        if (cl_[c].used) drop_client(int(c));
    core_.clear_actions();
    close_listener();
    if (ep_ >= 0) {
        close(ep_);
        ep_ = -1;
    }
}

bool Server::listen_on(const char* path) {
    close_listener();
    if (strlen(path) >= sizeof path_) return false;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path, strlen(path));
    (void)unlink(path);
    if (bind(fd, (struct sockaddr*)&sa, sizeof sa) != 0 || chmod(path, 0666) != 0 ||
        listen(fd, 64) != 0) {
        close(fd);
        return false;
    }
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN;
    ev.data.u32 = kListenTag;
    if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        (void)unlink(path);
        return false;
    }
    listen_ = fd;
    memcpy(path_, path, strlen(path) + 1);
    return true;
}

void Server::close_listener() {
    if (listen_ >= 0) {
        close(listen_);
        listen_ = -1;
    }
    if (path_[0]) {
        (void)unlink(path_);
        path_[0] = 0;
    }
}

int Server::add_client(int fd) {
    const int fl = fcntl(fd, F_GETFL);
    uint32_t uid = 0;
    int c = -1;
    if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0 || !uidfn_(fd, uidctx_, &uid) ||
        core_.on_connect(uid, clock_(), &c) != ConnectResult::Ok) {
        close(fd);
        return -1;
    }
    Cl& k = cl_[c];
    memset(&k, 0, sizeof k);
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN | EPOLLRDHUP;
    ev.data.u32 = uint32_t(c);
    if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        core_.on_disconnect(c);
        close(fd);
        return -1;
    }
    k.used = true;
    k.fd = fd;
    nclients_++;
    return c;
}

void Server::set_want_out(int c, bool on) {
    Cl& k = cl_[c];
    if (k.want_out == on) return;
    k.want_out = on;
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN | EPOLLRDHUP | (on ? uint32_t(EPOLLOUT) : 0u);
    ev.data.u32 = uint32_t(c);
    (void)epoll_ctl(ep_, EPOLL_CTL_MOD, k.fd, &ev);
}

bool Server::make_out(const Msg& m, Out* o) {
    memset(o, 0, sizeof *o);
    size_t n = 0;
    if (!msg_encode(m, Dir::ToClient, o->data, sizeof o->data, &n)) return false;
    o->n = uint32_t(n);
    o->nfds = msg_required_fds(m);
    return true;
}

bool Server::flush(int c) {
    Cl& k = cl_[c];
    while (k.count) {
        Out& o = k.q[k.head];
        struct iovec iov;
        iov.iov_base = o.data;
        iov.iov_len = o.n;
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        alignas(struct cmsghdr) char ctl[CMSG_SPACE(kBuffers * sizeof(int))];
        if (o.nfds) {
            memset(ctl, 0, sizeof ctl);
            mh.msg_control = ctl;
            mh.msg_controllen = CMSG_SPACE(o.nfds * sizeof(int));
            struct cmsghdr* cm = CMSG_FIRSTHDR(&mh);
            cm->cmsg_level = SOL_SOCKET;
            cm->cmsg_type = SCM_RIGHTS;
            cm->cmsg_len = CMSG_LEN(o.nfds * sizeof(int));
            memcpy(CMSG_DATA(cm), o.fds, o.nfds * sizeof(int));
        }
        const ssize_t r = sendmsg(k.fd, &mh, MSG_DONTWAIT | MSG_NOSIGNAL);
        if (r < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                set_want_out(c, true);
                return true;
            }
            return false;
        }
        for (uint32_t i = 0; i < o.nfds; i++) close(o.fds[i]);
        k.head = (k.head + 1) % kOutQueue;
        k.count--;
    }
    set_want_out(c, false);
    return true;
}

void Server::queue(int c, const Out& o) {
    Cl& k = cl_[c];
    if (k.count >= kOutQueue) {  // cliente que nao le: desconecta
        for (uint32_t i = 0; i < o.nfds; i++) close(o.fds[i]);
        slow_drops_++;
        drop_client(c);
        return;
    }
    k.q[(k.head + k.count) % kOutQueue] = o;
    k.count++;
    if (!flush(c)) drop_client(c);
}

void Server::reject(int c, uint32_t code) {
    Msg e;
    memset(&e, 0, sizeof e);
    e.type = kMsgError;
    e.v[0] = code;
    Out o;
    Cl& k = cl_[c];
    if (make_out(e, &o) && k.count < kOutQueue) {
        k.q[(k.head + k.count) % kOutQueue] = o;
        k.count++;
        (void)flush(c);  // melhor esforco: se o socket estiver cheio, o ERROR se perde
    }
    drop_client(c);
}

void Server::drop_client(int c) {
    if (c < 0 || c >= int(kMaxConns) || !cl_[c].used) return;
    Cl& k = cl_[c];
    (void)epoll_ctl(ep_, EPOLL_CTL_DEL, k.fd, nullptr);
    close(k.fd);
    for (uint32_t i = 0; i < k.count; i++) {
        const Out& o = k.q[(k.head + i) % kOutQueue];
        for (uint32_t j = 0; j < o.nfds; j++) close(o.fds[j]);
    }
    k.used = false;
    k.count = 0;
    nclients_--;
    core_.on_disconnect(c);
}

void Server::execute(const Action& a) {
    if (sink_) sink_->on_action(a);
    if (a.client < 0 || a.client >= int(kMaxConns) || !cl_[a.client].used) return;
    if (a.kind == ActionKind::Close) {
        drop_client(a.client);
        return;
    }
    if (a.kind != ActionKind::Send) return;
    Out o;
    if (!make_out(a.msg, &o)) {  // bug do nucleo: nao deixa o cliente pendurado
        drop_client(a.client);
        return;
    }
    for (uint32_t i = 0; i < o.nfds; i++) {
        const uint64_t h = a.handles[i];
        const int d = h ? fcntl(MemfdAllocator::fd_of(h), F_DUPFD_CLOEXEC, 0) : -1;
        if (d < 0) {
            for (uint32_t j = 0; j < i; j++) close(o.fds[j]);
            drop_client(a.client);
            return;
        }
        o.fds[i] = d;
    }
    queue(a.client, o);
}

void Server::run_actions() {
    for (int round = 0; round < 16 && core_.action_count(); round++) {
        const size_t n = core_.action_count();
        for (size_t i = 0; i < n; i++) tmp_[i] = core_.action(i);
        core_.clear_actions();
        for (size_t i = 0; i < n; i++) execute(tmp_[i]);
    }
}

void Server::read_client(int c) {
    for (uint32_t round = 0; round < kRecvPerEvent; round++) {
        Cl& k = cl_[c];
        if (!k.used) return;
        uint8_t buf[kMsgMaxSize + 1];
        alignas(struct cmsghdr) char ctl[CMSG_SPACE(kMaxRecvFds * sizeof(int))];
        struct iovec iov;
        iov.iov_base = buf;
        iov.iov_len = sizeof buf;
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = ctl;
        mh.msg_controllen = sizeof ctl;
        const ssize_t r = recvmsg(k.fd, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (r < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            drop_client(c);
            return;
        }
        int fds[kMaxRecvFds];
        uint32_t nfds = 0;
        for (struct cmsghdr* cm = CMSG_FIRSTHDR(&mh); cm; cm = CMSG_NXTHDR(&mh, cm)) {
            if (cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS) continue;
            const size_t cnt = (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            for (size_t i = 0; i < cnt && nfds < kMaxRecvFds; i++) {
                int fd;
                memcpy(&fd, CMSG_DATA(cm) + i * sizeof(int), sizeof fd);
                fds[nfds++] = fd;
            }
        }
        auto close_fds = [&]() {
            for (uint32_t i = 0; i < nfds; i++) close(fds[i]);
        };
        if (r == 0) {  // fim da conexao (ou datagrama vazio: tambem nao e valido)
            close_fds();
            drop_client(c);
            return;
        }
        if (mh.msg_flags & MSG_CTRUNC) {
            close_fds();
            reject(c, kErrFds);
            return;
        }
        if ((mh.msg_flags & MSG_TRUNC) || size_t(r) > kMsgMaxSize) {
            close_fds();
            reject(c, kErrSize);
            return;
        }
        Msg m;
        const DecodeError de = msg_decode(buf, size_t(r), nfds, Dir::ToServer, &m);
        if (de != DecodeError::Ok) {
            close_fds();
            reject(c, de == DecodeError::BadFds ? kErrFds : kErrInvalid);
            return;
        }
        close_fds();  // fence do COMMIT: aceito e fechado nesta fatia (ver fatia 4)
        core_.on_message(c, m, clock_());
        run_actions();
    }
}

void Server::accept_all() {
    for (;;) {
        const int fd = accept4(listen_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) return;
        (void)add_client(fd);
    }
}

int Server::poll(int timeout_ms) {
    if (ep_ < 0) return 0;
    struct epoll_event ev[16];
    const int n = epoll_wait(ep_, ev, 16, timeout_ms);
    int handled = 0;
    for (int i = 0; i < n; i++) {
        handled++;
        if (ev[i].data.u32 == kListenTag) {
            accept_all();
            continue;
        }
        const int c = int(ev[i].data.u32);
        if (c < 0 || c >= int(kMaxConns) || !cl_[c].used) continue;
        if ((ev[i].events & EPOLLOUT) && !flush(c)) {
            drop_client(c);
            continue;
        }
        if (ev[i].events & (EPOLLIN | EPOLLHUP | EPOLLERR | EPOLLRDHUP)) read_client(c);
    }
    run_actions();
    return handled;
}
