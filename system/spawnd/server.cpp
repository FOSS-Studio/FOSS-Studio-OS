// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "server.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace {
constexpr uint32_t kListenTag = 0xFFFFFFFFu;
constexpr uint32_t kClientTag = 0;
constexpr size_t kMaxRecvFds = 4;
}  // namespace

bool sp_peercred_uid(int fd, void*, uint32_t* uid) {
    struct ucred cr;
    socklen_t l = sizeof cr;
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &l) != 0 || l != sizeof cr) return false;
    *uid = cr.uid;
    return true;
}

SpawnServer::SpawnServer(SpawnBackend* be)
    : be_(be),
      uidfn_(sp_peercred_uid),
      uidctx_(nullptr),
      appsd_uid_(kSpDefaultAppsdUid),
      ep_(epoll_create1(EPOLL_CLOEXEC)),
      listen_(-1),
      fd_(-1) {
    path_[0] = 0;
}

SpawnServer::~SpawnServer() { shutdown(); }

void SpawnServer::shutdown() {
    drop_client();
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

bool SpawnServer::open_listener(const char* path) {
    if (ep_ < 0 || strlen(path) >= sizeof path_) return false;
    struct sockaddr_un sa;
    if (strlen(path) >= sizeof sa.sun_path) return false;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path, strlen(path));
    (void)unlink(path);
    if (bind(fd, (struct sockaddr*)&sa, sizeof sa) != 0 || chmod(path, 0666) != 0 ||
        listen(fd, 8) != 0) {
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

bool SpawnServer::listen_on(const char* path, uint32_t appsd_uid) {
    if (appsd_uid >= kSpSystemUidLimit) return false;  // o appsd e processo de sistema
    if (listen_ >= 0) {
        close(listen_);
        listen_ = -1;
        if (path_[0]) (void)unlink(path_);
        path_[0] = 0;
    }
    if (!open_listener(path)) return false;
    appsd_uid_ = appsd_uid;
    return true;
}

bool SpawnServer::add_client(int fd) {
    if (fd < 0) return false;
    uint32_t uid = 0;
    if (fd_ >= 0 || ep_ < 0 || !uidfn_(fd, uidctx_, &uid) || uid != appsd_uid_) {
        close(fd);
        return false;
    }
    const int fl = fcntl(fd, F_GETFL, 0);
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN | EPOLLRDHUP;
    ev.data.u32 = kClientTag;
    if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0 ||
        epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        return false;
    }
    fd_ = fd;
    send_live();
    return true;
}

// Conta ao appsd novo o que ja roda (ele nao guarda isso e o spawnd e o pai dos apps): um
// LIVE por app, com o ultimo estado pedido. Se a conexao nao aguentar, cai e o appsd reconecta.
void SpawnServer::send_live() {
    for (uint32_t uid = table_.next_running(0); uid != 0; uid = table_.next_running(uid + 1)) {
        SpMsg m;
        memset(&m, 0, sizeof m);
        m.type = kSpLive;
        m.uid = uid;
        m.state = table_.state_of(uid);
        if (!send_msg(m)) {
            drop_client();
            return;
        }
    }
}

void SpawnServer::drop_client() {
    if (fd_ < 0) return;
    if (ep_ >= 0) (void)epoll_ctl(ep_, EPOLL_CTL_DEL, fd_, nullptr);
    close(fd_);
    fd_ = -1;
}

void SpawnServer::accept_all() {
    for (;;) {
        const int fd = accept4(listen_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) return;
        (void)add_client(fd);
    }
}

bool SpawnServer::send_msg(const SpMsg& m) {
    uint8_t buf[kSpMaxSize];
    size_t n = 0;
    if (fd_ < 0 || !sp_encode(m, SpDir::ToClient, buf, sizeof buf, &n)) return false;
    // Mensagem pequena, sem fila: appsd que nao le perde a conexao (reconecta).
    return send(fd_, buf, n, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(n);
}

bool SpawnServer::handle(const SpMsg& m) {
    switch (m.type) {
    case kSpSpawn: {
        const bool in_range = m.uid >= kSpAppUidFirst && m.uid <= kSpAppUidLast;
        const bool inst = in_range && be_->installed(m.uid);
        SpMsg reply;
        bool do_spawn = false;
        if (!spawn_handle(m, inst, table_.running(m.uid), &reply, &do_spawn)) return false;
        if (do_spawn) {
            if (be_->spawn(m.uid) == kSpOk) (void)table_.mark_started(m.uid);
            else reply.code = kSpFailed;
        }
        return send_msg(reply);
    }
    case kSpKill: {
        bool do_kill = false;
        if (!kill_handle(m, table_.running(m.uid), &do_kill)) return false;
        if (do_kill) be_->kill_app(m.uid);
        return true;
    }
    case kSpSetState: {
        bool do_apply = false;
        if (!state_handle(m, table_.running(m.uid), &do_apply)) return false;
        if (do_apply) {
            be_->set_state(m.uid, m.state);
            (void)table_.set_state(m.uid, m.state);
        }
        return true;
    }
    default:
        return false;
    }
}

void SpawnServer::read_client() {
    for (uint32_t k = 0; k < kSpRecvPerEvent && fd_ >= 0; k++) {
        uint8_t buf[kSpMaxSize + 1];
        union {
            char b[CMSG_SPACE(sizeof(int) * kMaxRecvFds)];
            struct cmsghdr align;
        } ctl;
        struct iovec iov;
        iov.iov_base = buf;
        iov.iov_len = sizeof buf;
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = ctl.b;
        mh.msg_controllen = sizeof ctl.b;
        const ssize_t n = recvmsg(fd_, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            drop_client();
            return;
        }
        // Descritores que chegarem junto nao servem a este canal: fecha todos.
        uint32_t nfds = 0;
        for (struct cmsghdr* c = CMSG_FIRSTHDR(&mh); c; c = CMSG_NXTHDR(&mh, c)) {
            if (c->cmsg_level != SOL_SOCKET || c->cmsg_type != SCM_RIGHTS) continue;
            const size_t cnt = (c->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            for (size_t i = 0; i < cnt; i++) {
                int f;
                memcpy(&f, CMSG_DATA(c) + i * sizeof(int), sizeof f);
                close(f);
                nfds++;
            }
        }
        SpMsg m;
        if (n == 0 || (mh.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) || size_t(n) > kSpMaxSize ||
            sp_decode(buf, size_t(n), nfds, SpDir::ToServer, &m) != SpDecodeError::Ok ||
            !handle(m)) {
            drop_client();
            return;
        }
    }
}

int SpawnServer::poll(int timeout_ms, const sigset_t* mask) {
    if (ep_ < 0) return 0;
    struct epoll_event ev[4];
    const int n = epoll_pwait(ep_, ev, 4, timeout_ms, mask);
    int handled = 0;
    for (int i = 0; i < n; i++) {
        handled++;
        if (ev[i].data.u32 == kListenTag) accept_all();
        else if (fd_ >= 0) read_client();
    }
    return handled;
}

bool SpawnServer::notify_exited(uint32_t uid, uint32_t how, uint32_t value) {
    SpMsg m;
    if (!exited_msg(uid, how, value, &m)) return false;
    if (!table_.mark_exited(uid)) return false;
    if (fd_ < 0) return false;
    if (!send_msg(m)) {
        drop_client();
        return false;
    }
    return true;
}
