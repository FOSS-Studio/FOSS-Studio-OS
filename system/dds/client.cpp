// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "client.h"

#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

namespace {
uint64_t now_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000 + uint64_t(ts.tv_nsec) / 1000000;
}
constexpr int kMaxPerPump = 64;
}  // namespace

DdsClient::DdsClient() : fd_(-1), screen_{}, wins_{}, created_(0), want_created_(0), last_id_(0), trim_(false), screen_changed_(false), welcomed_(false), err_(0), in_q_{}, in_head_(0), in_n_(0), in_drop_(0) {}

DdsClient::~DdsClient() { close_conn(); }

void DdsClient::unmap(Win* w) {
    for (auto& p : w->map) {
        if (p) munmap(p, w->len);
        p = nullptr;
    }
    w->len = 0;
    w->own = 0;
}

DdsClient::Win* DdsClient::find(uint32_t win) {
    if (win == 0) return nullptr;
    for (Win& w : wins_)
        if (w.used && w.id == win) return &w;
    return nullptr;
}
const DdsClient::Win* DdsClient::find(uint32_t win) const {
    if (win == 0) return nullptr;
    for (const Win& w : wins_)
        if (w.used && w.id == win) return &w;
    return nullptr;
}

void DdsClient::close_conn() {
    show_ = show_changed_ = false;
    for (Win& w : wins_) {
        unmap(&w);
        w = Win{};
    }
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
    created_ = want_created_ = last_id_ = 0;
    trim_ = screen_changed_ = welcomed_ = false;
    in_head_ = in_n_ = 0;
}

bool DdsClient::wait_until(bool (*done)(const DdsClient&), int timeout_ms) {
    const uint64_t end = now_ms() + uint64_t(timeout_ms < 0 ? 0 : timeout_ms);
    for (;;) {
        if (done(*this)) return true;
        if (fd_ < 0 || err_) return false;
        const uint64_t t = now_ms();
        const int left = t >= end ? 0 : int(end - t);
        if (pump(left) < 0) return false;
        if (done(*this)) return true;
        if (now_ms() >= end) return false;
    }
}

bool DdsClient::connect_to(const char* path, int timeout_ms) {
    close_conn();
    err_ = 0;
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof a.sun_path) return false;
    memcpy(a.sun_path, path, strlen(path) + 1);
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return false;
    if (connect(fd, reinterpret_cast<struct sockaddr*>(&a), sizeof a) != 0) {
        close(fd);
        return false;
    }
    return adopt(fd, timeout_ms);
}

bool DdsClient::adopt(int fd, int timeout_ms) {
    close_conn();
    err_ = 0;
    fd_ = fd;
    Msg h;
    memset(&h, 0, sizeof h);
    h.type = kMsgHello;
    h.v[0] = 2;  // versao do protocolo
    if (!send_msg(h) || !wait_until([](const DdsClient& c) { return c.welcomed_; }, timeout_ms)) {
        close_conn();
        return false;
    }
    return true;
}

bool DdsClient::send_msg(const Msg& m) {
    if (fd_ < 0) return false;
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (!msg_encode(m, Dir::ToServer, b, sizeof b, &n)) return false;
    return send(fd_, b, n, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(n);
}

uint32_t DdsClient::window_count() const {
    uint32_t n = 0;
    for (const Win& w : wins_) n += w.used;
    return n;
}
uint32_t DdsClient::width(uint32_t win) const { const Win* w = find(win); return w ? w->w : 0; }
uint32_t DdsClient::height(uint32_t win) const { const Win* w = find(win); return w ? w->h : 0; }
uint32_t DdsClient::generation(uint32_t win) const { const Win* w = find(win); return w ? w->gen : 0; }
uint32_t DdsClient::owned_mask(uint32_t win) const { const Win* w = find(win); return w ? w->own : 0; }
bool DdsClient::reclaimed(uint32_t win) const { const Win* w = find(win); return w && w->reclaimed; }

uint32_t DdsClient::create_window(uint32_t w, uint32_t h, uint32_t flags, int timeout_ms) {
    if (fd_ < 0 || !welcomed_ || window_count() >= kMaxWins) return 0;
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgCreateWindow;
    m.v[0] = w;
    m.v[1] = h;
    m.v[2] = flags;
    want_created_ = created_ + 1;
    if (!send_msg(m)) return 0;
    if (!wait_until([](const DdsClient& c) { return c.created_ >= c.want_created_; }, timeout_ms)) return 0;
    return last_id_;
}

bool DdsClient::acquire(uint32_t win, Buffer* out) {
    Win* w = find(win);
    if (!w || w->reclaimed) return false;
    for (uint32_t i = 0; i < 3; i++)
        if ((w->own & (1u << i)) && w->map[i]) {
            *out = Buffer{w->map[i], i, w->stride, w->w, w->h};
            return true;
        }
    return false;
}

bool DdsClient::commit(uint32_t win, uint32_t index, uint32_t x, uint32_t y, uint32_t cw, uint32_t ch) {
    Win* w = find(win);
    if (!w || w->reclaimed || index > 2 || !(w->own & (1u << index))) return false;
    if (cw == 0 || ch == 0 || uint64_t(x) + cw > w->w || uint64_t(y) + ch > w->h) return false;
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgCommit;
    m.v[kCommitWin] = win;
    m.v[kCommitGen] = w->gen;
    m.v[kCommitBuffer] = index;
    m.v[kCommitX] = x;
    m.v[kCommitY] = y;
    m.v[kCommitW] = cw;
    m.v[kCommitH] = ch;
    if (!send_msg(m)) return false;
    w->own &= ~(1u << index);
    return true;
}

static Msg win_msg(uint32_t type, uint32_t win) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.v[0] = win;
    return m;
}

bool DdsClient::request_frame(uint32_t win) { return find(win) && send_msg(win_msg(kMsgRequestFrame, win)); }
bool DdsClient::text_focus(uint32_t win, bool on) {
    if (!find(win)) return false;
    Msg m = win_msg(kMsgTextFocus, win);
    m.v[1] = on ? 1 : 0;
    return send_msg(m);
}
uint32_t DdsClient::keyboard_height(uint32_t win) const {
    const Win* w = find(win);
    return w ? w->kbd_h : 0;
}
bool DdsClient::take_keyboard_changed(uint32_t win) {
    Win* w = find(win);
    if (!w || !w->kbd_changed) return false;
    w->kbd_changed = false;
    return true;
}
bool DdsClient::nav_back() {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgNavBack;
    return send_msg(m);
}
bool DdsClient::type_text(uint32_t cp) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgTextInput;
    m.v[0] = cp;
    return msg_check(m, Dir::ToServer) && send_msg(m);
}
bool DdsClient::take_text_show(bool* show) {
    if (!show_changed_) return false;
    show_changed_ = false;
    if (show) *show = show_;
    return true;
}
bool DdsClient::move(uint32_t win, int32_t x, int32_t y) {
    if (!find(win)) return false;
    Msg m = win_msg(kMsgMove, win);
    m.v[1] = x;
    m.v[2] = y;
    return send_msg(m);
}
bool DdsClient::set_opacity(uint32_t win, uint32_t o) {
    if (!find(win)) return false;
    Msg m = win_msg(kMsgSetOpacity, win);
    m.v[1] = o;
    return send_msg(m);
}
bool DdsClient::animate(uint32_t win, uint32_t prop, int32_t x, int32_t y, uint32_t ms, uint32_t curve) {
    if (!find(win)) return false;
    Msg m = win_msg(kMsgAnimate, win);
    m.v[kAnimProp] = prop;
    m.v[kAnimX] = x;
    m.v[kAnimY] = y;
    m.v[kAnimMs] = ms;
    m.v[kAnimCurve] = curve;
    return send_msg(m);
}
bool DdsClient::resize(uint32_t win, uint32_t w, uint32_t h) {
    Win* k = find(win);
    if (!k || k->reclaimed) return false;
    Msg m = win_msg(kMsgResize, win);
    m.v[1] = w;
    m.v[2] = h;
    return send_msg(m);
}
bool DdsClient::begin_txn() {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgTxnBegin;
    return send_msg(m);
}
bool DdsClient::end_txn() {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kMsgTxnEnd;
    return send_msg(m);
}
bool DdsClient::destroy_window(uint32_t win) {
    Win* w = find(win);
    if (!w) return false;
    if (!send_msg(win_msg(kMsgDestroyWindow, win))) return false;
    unmap(w);
    *w = Win{};
    return true;
}

bool DdsClient::take_frame(uint32_t win, uint32_t* seq, uint64_t* target_ns) {
    Win* w = find(win);
    if (!w || !w->frame) return false;
    w->frame = false;
    if (seq) *seq = w->seq;
    if (target_ns) *target_ns = w->target;
    return true;
}
static bool input_droppable(const DdsClient::InputEvent& e) { return e.key ? e.b == kKeyRepeat : e.b == kTouchMove; }

void DdsClient::push_input(const InputEvent& e) {
    if (in_n_ == kInputQueue) {
        in_drop_++;
        // Cheia: sai o MOVE (ou a repeticao) mais antigo, porque o mais novo vale mais; se so ha eventos
        // que importam (DOWN, UP, CANCEL, tecla), um MOVE novo se perde e os outros tiram o mais antigo.
        uint32_t victim = in_n_;
        for (uint32_t i = 0; i < in_n_ && victim == in_n_; i++)
            if (input_droppable(in_q_[(in_head_ + i) % kInputQueue])) victim = i;
        if (victim == in_n_) {
            if (input_droppable(e)) return;
            victim = 0;
        }
        for (uint32_t i = victim; i + 1 < in_n_; i++) in_q_[(in_head_ + i) % kInputQueue] = in_q_[(in_head_ + i + 1) % kInputQueue];
        in_n_--;
    }
    in_q_[(in_head_ + in_n_) % kInputQueue] = e;
    in_n_++;
}

bool DdsClient::take_input(InputEvent* out) {
    if (in_n_ == 0) return false;
    if (out) *out = in_q_[in_head_];
    in_head_ = (in_head_ + 1) % kInputQueue;
    in_n_--;
    return true;
}

bool DdsClient::take_trim() {
    const bool t = trim_;
    trim_ = false;
    return t;
}
bool DdsClient::take_screen_changed() {
    const bool t = screen_changed_;
    screen_changed_ = false;
    return t;
}

bool DdsClient::map_buffers(Win* win, const Msg& m, const int* fds) {
    const uint32_t w = uint32_t(m.v[kBufW]), h = uint32_t(m.v[kBufH]), stride = uint32_t(m.v[kBufStride]);
    const uint64_t len = uint64_t(stride) * h;
    uint8_t* maps[3] = {nullptr, nullptr, nullptr};
    bool ok = stride >= uint64_t(w) * 4 && len > 0 && len <= (1ull << 31);
    for (int i = 0; i < 3 && ok; i++) {
        struct stat st;
        if (fstat(fds[i], &st) != 0 || uint64_t(st.st_size) < len) {
            ok = false;
            break;
        }
        void* p = mmap(nullptr, size_t(len), PROT_READ | PROT_WRITE, MAP_SHARED, fds[i], 0);
        if (p == MAP_FAILED) ok = false;
        else maps[i] = static_cast<uint8_t*>(p);
    }
    if (!ok) {
        for (auto* p : maps)
            if (p) munmap(p, size_t(len));
        return false;
    }
    unmap(win);
    for (int i = 0; i < 3; i++) win->map[i] = maps[i];
    win->len = size_t(len);
    win->w = w;
    win->h = h;
    win->stride = stride;
    win->gen = uint32_t(m.v[kBufGen]);
    win->own = 7;
    win->reclaimed = false;
    return true;
}

void DdsClient::handle(const Msg& m, const int* fds, int nfds) {
    switch (m.type) {
    case kMsgWelcome:
        screen_ = DdsScreen{uint32_t(m.v[2]), uint32_t(m.v[3]), uint32_t(m.v[4]), uint32_t(m.v[5])};
        welcomed_ = true;
        break;
    case kMsgWindowBuffers: {
        if (nfds != 3) break;
        const uint32_t id = uint32_t(m.v[kBufWin]);
        Win* w = find(id);
        const bool fresh = w == nullptr;
        if (fresh) {
            for (Win& s : wins_)
                if (!s.used) { w = &s; break; }
        }
        if (!w) { err_ = 0xFFFF; break; }  // o DDS deu mais janelas do que cabem
        if (!map_buffers(w, m, fds)) {
            err_ = 0xFFFF;  // buffers que nao servem: sem como seguir
            break;
        }
        if (fresh) {
            w->used = true;
            w->id = id;
            w->frame = false;
            w->kbd_h = 0;
            w->kbd_changed = false;
            created_++;
            last_id_ = id;
        }
        break;
    }
    case kMsgBufferReleased: {
        Win* w = find(uint32_t(m.v[0]));
        if (w && uint32_t(m.v[1]) == w->gen && m.v[2] >= 0 && m.v[2] <= 2 && w->map[m.v[2]]) w->own |= 1u << m.v[2];
        break;
    }
    case kMsgFrame: {
        Win* w = find(uint32_t(m.v[0]));
        if (w) {
            w->frame = true;
            w->seq = uint32_t(m.v[1]);
            w->target = uint64_t(m.v[2]);
        }
        break;
    }
    case kMsgBuffersReclaimed: {
        Win* w = find(uint32_t(m.v[0]));
        if (w) {
            unmap(w);
            w->reclaimed = true;
        }
        break;
    }
    case kMsgScreenChanged:
        screen_.w = uint32_t(m.v[0]);
        screen_.h = uint32_t(m.v[1]);
        screen_.refresh_mhz = uint32_t(m.v[3]);
        screen_changed_ = true;
        break;
    case kMsgTrim:
        trim_ = true;
        break;
    case kMsgTouch:
        if (find(uint32_t(m.v[kTouchWin]))) {
            InputEvent e{};
            e.key = false;
            e.win = uint32_t(m.v[kTouchWin]);
            e.a = uint32_t(m.v[kTouchId]);
            e.b = uint32_t(m.v[kTouchPhaseF]);
            e.x = int32_t(m.v[kTouchX]);
            e.y = int32_t(m.v[kTouchY]);
            e.t_ns = uint64_t(m.v[kTouchTime]);
            push_input(e);
        }
        break;
    case kMsgKey:
        if (find(uint32_t(m.v[kKeyWin]))) {
            InputEvent e{};
            e.key = true;
            e.win = uint32_t(m.v[kKeyWin]);
            e.a = uint32_t(m.v[kKeyCode]);
            e.b = uint32_t(m.v[kKeyStateF]);
            e.mods = uint32_t(m.v[kKeyMods]);
            e.t_ns = uint64_t(m.v[kKeyTime]);
            push_input(e);
        }
        break;
    case kMsgText:
        if (find(uint32_t(m.v[0]))) {
            InputEvent e{};
            e.text = true;
            e.win = uint32_t(m.v[0]);
            e.a = uint32_t(m.v[1]);
            push_input(e);
        }
        break;
    case kMsgKeyboard: {
        Win* w = find(uint32_t(m.v[0]));
        if (w) {
            w->kbd_h = uint32_t(m.v[1]);
            w->kbd_changed = true;
        }
        break;
    }
    case kMsgTextShow:
        show_ = m.v[0] != 0;
        show_changed_ = true;
        break;
    case kMsgError:
        err_ = uint32_t(m.v[0]);
        break;
    default:
        break;
    }
}

int DdsClient::pump(int timeout_ms) {
    if (fd_ < 0) return -1;
    struct pollfd p = {fd_, POLLIN, 0};
    const int r = poll(&p, 1, timeout_ms);  // EINTR acorda: o app confere o sinal e chama de novo
    if (r < 0 && errno != EINTR) { close_conn(); return -1; }
    int handled = 0;
    for (int i = 0; i < kMaxPerPump; i++) {
        uint8_t buf[512];
        alignas(struct cmsghdr) char ctl[CMSG_SPACE(8 * sizeof(int))];
        struct iovec iov = {buf, sizeof buf};
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = ctl;
        mh.msg_controllen = sizeof ctl;
        const ssize_t n = recvmsg(fd_, &mh, MSG_DONTWAIT | MSG_CMSG_CLOEXEC);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) break;
        int fds[8], nfds = 0;
        for (struct cmsghdr* cm = CMSG_FIRSTHDR(&mh); cm; cm = CMSG_NXTHDR(&mh, cm)) {
            if (cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SCM_RIGHTS) continue;
            const size_t cnt = (cm->cmsg_len - CMSG_LEN(0)) / sizeof(int);
            for (size_t k = 0; k < cnt; k++) {
                int f;
                memcpy(&f, CMSG_DATA(cm) + k * sizeof(int), sizeof f);
                if (nfds < 8) fds[nfds++] = f;
                else close(f);
            }
        }
        Msg m;
        const bool ok = n > 0 && !(mh.msg_flags & (MSG_TRUNC | MSG_CTRUNC)) &&
                        msg_decode(buf, size_t(n), uint32_t(nfds), Dir::ToClient, &m) == DecodeError::Ok;
        if (ok) handle(m, fds, nfds);
        for (int k = 0; k < nfds; k++) close(fds[k]);
        if (!ok) {  // fim da conexao (n == 0), erro ou lixo: fecha
            close_conn();
            return -1;
        }
        handled++;
        if (err_ == 0xFFFF) {
            close_conn();
            return -1;
        }
    }
    return handled;
}
