// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "server.h"

#include "memfd_alloc.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

namespace {
constexpr uint32_t kListenTag = 0xFFFFFFFFu;
constexpr uint32_t kCtlListenTag = 0xFFFFFFFEu;
constexpr uint32_t kTimerTag = 0xFFFFFFFDu;
constexpr uint32_t kInputListenTag = 0xFFFFFFFCu;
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
      ep_(epoll_create1(EPOLL_CLOEXEC)), listen_(-1), ctl_listen_(-1), input_listen_(-1), timer_(-1), timer_on_(false),
      appsd_uid_(kDefaultAppsdUid), inputd_uid_(kDefaultInputdUid), input_(nullptr), nclients_(0), slow_drops_(0), ctl_(core) {
    path_[0] = 0;
    ctl_path_[0] = 0;
    input_path_[0] = 0;
    memset(cl_, 0, sizeof cl_);
    // O temporizador de FRAME nasce desarmado e so e armado enquanto houver pedido
    // de FRAME ou prazo correndo (sync_timer): app parado nao acorda o aparelho.
    timer_ = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    if (timer_ >= 0) {
        struct epoll_event ev;
        memset(&ev, 0, sizeof ev);
        ev.events = EPOLLIN;
        ev.data.u32 = kTimerTag;
        if (ep_ < 0 || epoll_ctl(ep_, EPOLL_CTL_ADD, timer_, &ev) != 0) {
            close(timer_);
            timer_ = -1;
        }
    }
}

Server::~Server() { shutdown(); }

void Server::shutdown() {
    for (int c = 0; c <= kInputIdx; c++)
        if (cl_[c].used) drop_client(c);
    core_.clear_actions();
    close_listener();
    close_ctl_listener();
    close_input_listener();
    if (timer_ >= 0) {
        close(timer_);
        timer_ = -1;
        timer_on_ = false;
    }
    if (ep_ >= 0) {
        close(ep_);
        ep_ = -1;
    }
}

int Server::open_listener(const char* path, uint32_t tag) {
    if (strlen(path) >= sizeof path_) return -1;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path, strlen(path));
    (void)unlink(path);
    if (bind(fd, (struct sockaddr*)&sa, sizeof sa) != 0 || chmod(path, 0666) != 0 ||
        listen(fd, 64) != 0) {
        close(fd);
        return -1;
    }
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN;
    ev.data.u32 = tag;
    if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        (void)unlink(path);
        return -1;
    }
    return fd;
}

bool Server::listen_on(const char* path) {
    close_listener();
    const int fd = open_listener(path, kListenTag);
    if (fd < 0) return false;
    listen_ = fd;
    memcpy(path_, path, strlen(path) + 1);
    return true;
}

bool Server::listen_ctl(const char* path, uint32_t appsd_uid) {
    close_ctl_listener();
    if (appsd_uid >= kSystemUidLimit) return false;  // o appsd e processo de sistema
    const int fd = open_listener(path, kCtlListenTag);
    if (fd < 0) return false;
    ctl_listen_ = fd;
    appsd_uid_ = appsd_uid;
    memcpy(ctl_path_, path, strlen(path) + 1);
    return true;
}

void Server::close_ctl_listener() {
    if (ctl_listen_ >= 0) {
        close(ctl_listen_);
        ctl_listen_ = -1;
    }
    if (ctl_path_[0]) {
        (void)unlink(ctl_path_);
        ctl_path_[0] = 0;
    }
}

bool Server::add_ctl(int fd) {
    const int fl = fcntl(fd, F_GETFL);
    uint32_t uid = 0;
    // Recusa sem resposta: outro uid, ja ha appsd conectado ou erro de sistema.
    if (cl_[kCtlIdx].used || fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0 ||
        !uidfn_(fd, uidctx_, &uid) || uid != appsd_uid_) {
        close(fd);
        return false;
    }
    Cl& k = cl_[kCtlIdx];
    memset(&k, 0, sizeof k);
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN | EPOLLRDHUP;
    ev.data.u32 = uint32_t(kCtlIdx);
    if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        return false;
    }
    k.used = true;
    k.fd = fd;
    ctl_.reset();
    // O appsd pode ter reiniciado: ele recebe o estado atual sem precisar perguntar.
    uint32_t ids[kMaxWindows], uids[kMaxWindows];
    const uint32_t n = core_.list_windows(ids, uids, kMaxWindows);
    for (uint32_t i = 0; i < n && cl_[kCtlIdx].used; i++) {
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = kCtlWindowNew;
        m.v[0] = ids[i];
        m.v[1] = uids[i];
        send_ctl(m);
    }
    return cl_[kCtlIdx].used;
}

bool Server::listen_input(const char* path, uint32_t inputd_uid) {
    close_input_listener();
    if (inputd_uid >= kSystemUidLimit) return false;  // o inputd e processo de sistema
    const int fd = open_listener(path, kInputListenTag);
    if (fd < 0) return false;
    input_listen_ = fd;
    inputd_uid_ = inputd_uid;
    memcpy(input_path_, path, strlen(path) + 1);
    return true;
}

void Server::close_input_listener() {
    if (input_listen_ >= 0) {
        close(input_listen_);
        input_listen_ = -1;
    }
    if (input_path_[0]) {
        (void)unlink(input_path_);
        input_path_[0] = 0;
    }
}

bool Server::add_input(int fd) {
    const int fl = fcntl(fd, F_GETFL);
    uint32_t uid = 0;
    // Recusa sem resposta: outro uid, ja ha inputd conectado ou erro de sistema.
    if (cl_[kInputIdx].used || fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0 || !uidfn_(fd, uidctx_, &uid) || uid != inputd_uid_) {
        close(fd);
        return false;
    }
    Cl& k = cl_[kInputIdx];
    memset(&k, 0, sizeof k);
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN | EPOLLRDHUP;
    ev.data.u32 = uint32_t(kInputIdx);
    if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        return false;
    }
    k.used = true;
    k.fd = fd;
    return true;
}

void Server::accept_input() {
    for (;;) {
        const int fd = accept4(input_listen_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) return;
        (void)add_input(fd);
    }
}

uint32_t Server::queued(int client) const {
    if (client < 0 || client >= int(kMaxConns) || !cl_[client].used) return 0;
    return cl_[client].count;
}

void Server::accept_ctl() {
    for (;;) {
        const int fd = accept4(ctl_listen_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) return;
        (void)add_ctl(fd);
    }
}

void Server::send_ctl(const Msg& m) {
    if (!cl_[kCtlIdx].used) return;
    Out o;
    memset(&o, 0, sizeof o);
    size_t n = 0;
    if (!msg_encode(Chan::Ctl, m, Dir::ToClient, o.data, sizeof o.data, &n)) return;
    o.n = uint32_t(n);
    queue(kCtlIdx, o);  // appsd que nao le: canal derrubado (o appsd reconecta e recebe WINDOW_NEW)
}

void Server::sync_timer() {
    const bool want = core_.needs_tick();
    if (timer_ < 0 || want == timer_on_) return;
    struct itimerspec its;
    memset(&its, 0, sizeof its);
    if (want) {
        const uint64_t mhz = core_.refresh_mhz() ? core_.refresh_mhz() : 60000;
        const uint64_t ns = 1000000000000ull / mhz;
        its.it_interval.tv_sec = its.it_value.tv_sec = time_t(ns / 1000000000ull);
        its.it_interval.tv_nsec = its.it_value.tv_nsec = long(ns % 1000000000ull);
    }
    if (timerfd_settime(timer_, 0, &its, nullptr) == 0) timer_on_ = want;
}

void Server::on_timer() {
    uint64_t expirations = 0;
    if (read(timer_, &expirations, sizeof expirations) != ssize_t(sizeof expirations)) return;
    const uint64_t mhz = core_.refresh_mhz() ? core_.refresh_mhz() : 60000;
    const uint64_t now = clock_();
    core_.on_tick(now);
    (void)core_.on_vsync(now + 1000000000000ull / mhz, now);
    run_actions();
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
    if (c == kCtlIdx || c == kInputIdx) {  // estes canais nao tem ERROR: violacao derruba o canal
        drop_client(c);
        return;
    }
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
    if (c < 0 || c > kInputIdx || !cl_[c].used) return;
    Cl& k = cl_[c];
    (void)epoll_ctl(ep_, EPOLL_CTL_DEL, k.fd, nullptr);
    close(k.fd);
    for (uint32_t i = 0; i < k.count; i++) {
        const Out& o = k.q[(k.head + i) % kOutQueue];
        for (uint32_t j = 0; j < o.nfds; j++) close(o.fds[j]);
    }
    k.used = false;
    k.count = 0;
    if (c == kCtlIdx) {  // so o canal de controle caiu; os apps seguem
        ctl_.reset();
        return;
    }
    if (c == kInputIdx) {  // so o inputd caiu: os toques em andamento viram CANCEL
        if (input_) input_->on_input_closed();
        return;
    }
    nclients_--;
    core_.on_disconnect(c);
}

void Server::execute(const Action& a) {
    if (sink_) sink_->on_action(a);
    // Avisos ao appsd (antes da checagem do cliente: o app ja pode ter caido).
    uint32_t ctl_type = 0;
    switch (a.kind) {
    case ActionKind::WindowCreated: ctl_type = kCtlWindowNew; break;
    case ActionKind::WindowDestroyed: ctl_type = kCtlWindowGone; break;
    case ActionKind::Unresponsive: ctl_type = kCtlUnresponsive; break;
    case ActionKind::SnapshotReady: ctl_type = kCtlSnapshotReady; break;
    default: break;
    }
    if (ctl_type) {
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = ctl_type;
        m.v[0] = a.win;
        if (ctl_type == kCtlWindowNew) m.v[1] = a.uid;
        send_ctl(m);
    }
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
        const bool is_ctl = c == kCtlIdx, is_input = c == kInputIdx;
        const DecodeError de = msg_decode(is_ctl ? Chan::Ctl : is_input ? Chan::Input : Chan::App, buf, size_t(r), nfds, Dir::ToServer, &m);
        if (de != DecodeError::Ok) {
            close_fds();
            reject(c, de == DecodeError::BadFds ? kErrFds : kErrInvalid);
            return;
        }
        close_fds();  // fence do COMMIT: aceito e fechado nesta fatia (ver fatia 4)
        if (is_input) {
            if (input_) input_->on_input(m);
        } else if (is_ctl) {
            if (!ctl_.on_message(m, clock_())) {
                drop_client(c);
                return;
            }
        } else {
            core_.on_message(c, m, clock_());
        }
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
        if (ev[i].data.u32 == kCtlListenTag) {
            accept_ctl();
            continue;
        }
        if (ev[i].data.u32 == kInputListenTag) {
            accept_input();
            continue;
        }
        if (ev[i].data.u32 == kTimerTag) {
            on_timer();
            continue;
        }
        const int c = int(ev[i].data.u32);
        if (c < 0 || c > kInputIdx || !cl_[c].used) continue;
        if ((ev[i].events & EPOLLOUT) && !flush(c)) {
            drop_client(c);
            continue;
        }
        if (ev[i].events & (EPOLLIN | EPOLLHUP | EPOLLERR | EPOLLRDHUP)) read_client(c);
    }
    run_actions();
    sync_timer();
    return handled;
}
