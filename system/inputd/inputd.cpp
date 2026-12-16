// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "inputd.h"

#include "msg.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

namespace {
constexpr uint32_t kDdsTag = 1000;
constexpr size_t kReadBatch = 64;

int64_t mono_ms() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}
}  // namespace

Inputd::Inputd(const InputdConfig& cfg)
    : cfg_(cfg), ep_(-1), dds_(-1), sent_(0), lost_(0), resets_(0), next_scan_ms_(0), next_connect_ms_(0), nrefused_(0), nignored_(0) {
    memset(dev_, 0, sizeof dev_);
    memset(refused_, 0, sizeof refused_);
    memset(ignored_, 0, sizeof ignored_);
    ep_ = epoll_create1(EPOLL_CLOEXEC);
}

Inputd::~Inputd() {
    for (uint32_t i = 0; i < kMaxDevices; i++)
        if (dev_[i].used) remove_dev(i, nullptr);
    if (dds_ >= 0) close(dds_);
    if (ep_ >= 0) close(ep_);
}

uint64_t Inputd::now_ns() const {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec);
}

void Inputd::log(const char* msg) {
    if (cfg_.log_fd < 0) return;
    char line[256];
    const int n = snprintf(line, sizeof line, "%s\n", msg);
    if (n > 0 && write(cfg_.log_fd, line, size_t(n)) < 0) return;
}

uint32_t Inputd::device_count() const {
    uint32_t n = 0;
    for (const Dev& d : dev_) n += d.used;
    return n;
}

uint32_t Inputd::active_touches() const {
    uint32_t n = 0;
    for (const Dev& d : dev_)
        if (d.used) n += d.tr->active();
    return n;
}

bool Inputd::start() {
    if (ep_ < 0) {
        log("inputd: sem epoll");
        return false;
    }
    scan();
    next_scan_ms_ = mono_ms() + cfg_.rescan_ms;
    (void)try_connect();
    return true;
}

bool Inputd::add_device(int fd, const DevCaps& caps, const char* name, bool mono_time) {
    if (ep_ < 0 || fd < 0) {
        if (fd >= 0) close(fd);
        return false;
    }
    for (uint32_t i = 0; i < kMaxDevices; i++) {
        if (dev_[i].used) continue;
        Tracker* tr = new Tracker(caps, int(i), &pool_, this);
        struct epoll_event ev;
        memset(&ev, 0, sizeof ev);
        ev.events = EPOLLIN;
        ev.data.u32 = i;
        if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
            delete tr;
            close(fd);
            return false;
        }
        Dev& d = dev_[i];
        d.used = true;
        d.mono = mono_time;
        d.fd = fd;
        d.tr = tr;
        snprintf(d.name, sizeof d.name, "%s", name);
        return true;
    }
    close(fd);
    return false;
}

void Inputd::remove_dev(uint32_t i, const char* why) {
    Dev& d = dev_[i];
    if (!d.used) return;
    d.tr->cancel_all(now_ns());
    d.tr->reset();
    delete d.tr;
    (void)epoll_ctl(ep_, EPOLL_CTL_DEL, d.fd, nullptr);
    close(d.fd);
    if (why) {
        char m[120];
        snprintf(m, sizeof m, "inputd: %s saiu (%s)", d.name, why);
        log(m);
    }
    memset(&d, 0, sizeof d);
}

void Inputd::ignore(const char* name) {
    if (nignored_ < sizeof ignored_ / sizeof ignored_[0]) snprintf(ignored_[nignored_++], sizeof ignored_[0], "%.31s", name);
}

bool Inputd::is_ignored(const char* name) const {
    for (uint32_t i = 0; i < nignored_; i++)
        if (strcmp(ignored_[i], name) == 0) return true;
    return false;
}

// Abre um no de /dev/input, olha o que ele faz e fica com ele se for toque ou teclado.
bool Inputd::open_node(const char* path, const char* name) {
    const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        bool seen = false;
        for (uint32_t i = 0; i < nrefused_; i++) seen = seen || strcmp(refused_[i], name) == 0;
        if (!seen && nrefused_ < sizeof refused_ / sizeof refused_[0]) {
            snprintf(refused_[nrefused_++], sizeof refused_[0], "%s", name);
            char m[120];
            snprintf(m, sizeof m, "inputd: nao abri %s: %s", path, strerror(errno));
            log(m);
        }
        return false;
    }
    uint8_t evb[(EV_MAX + 8) / 8] = {0}, keyb[(KEY_MAX + 8) / 8] = {0}, absb[(ABS_MAX + 8) / 8] = {0};
    if (ioctl(fd, EVIOCGBIT(0, sizeof evb), evb) < 0) {  // nao e evdev
        close(fd);
        ignore(name);
        return false;
    }
    if (bit_set(evb, sizeof evb, EV_KEY)) (void)ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keyb), keyb);
    if (bit_set(evb, sizeof evb, EV_ABS)) (void)ioctl(fd, EVIOCGBIT(EV_ABS, sizeof absb), absb);
    DevCaps caps = classify(EvBits{evb, sizeof evb, keyb, sizeof keyb, absb, sizeof absb});
    if (caps.touch()) {
        struct input_absinfo ax, ay;
        const int cx = caps.mt ? ABS_MT_POSITION_X : ABS_X, cy = caps.mt ? ABS_MT_POSITION_Y : ABS_Y;
        if (ioctl(fd, EVIOCGABS(cx), &ax) < 0 || ioctl(fd, EVIOCGABS(cy), &ay) < 0 || ax.maximum <= ax.minimum || ay.maximum <= ay.minimum) {
            caps.mt = caps.st = false;  // sem intervalo nao ha como normalizar
        } else {
            caps.x = AbsRange{ax.minimum, ax.maximum};
            caps.y = AbsRange{ay.minimum, ay.maximum};
        }
    }
    if (!caps.touch() && !caps.keyboard) {  // nem toque nem teclado: nao e com ele
        close(fd);
        ignore(name);
        return false;
    }
    int clk = CLOCK_MONOTONIC;
    const bool mono = ioctl(fd, EVIOCSCLOCKID, &clk) == 0;
    char dn[48] = "?";
    if (ioctl(fd, EVIOCGNAME(sizeof dn), dn) < 0) snprintf(dn, sizeof dn, "?");
    char nm[128];
    snprintf(nm, sizeof nm, "%.60s (%.47s)", name, dn);
    if (!add_device(fd, caps, nm, mono)) {
        log("inputd: sem lugar para mais um dispositivo");
        return false;
    }
    char m[256];
    snprintf(m, sizeof m, "inputd: %s:%s%s%s", nm, caps.mt ? " multitoque" : caps.st ? " ponteiro-absoluto" : "", caps.keyboard ? " teclado" : "", mono ? "" : " (relogio do kernel nao e monotonico)");
    log(m);
    return true;
}

void Inputd::scan() {
    DIR* d = opendir(cfg_.dev_dir);
    if (!d) return;
    while (const struct dirent* e = readdir(d)) {
        if (strncmp(e->d_name, "event", 5) != 0) continue;
        char path[512], name[256];
        snprintf(path, sizeof path, "%.200s/%.200s", cfg_.dev_dir, e->d_name);
        snprintf(name, sizeof name, "%.200s", e->d_name);
        bool have = false;
        for (const Dev& v : dev_) have = have || (v.used && strncmp(v.name, name, strlen(name)) == 0 && (v.name[strlen(name)] == ' ' || v.name[strlen(name)] == 0));
        if (!have && !is_ignored(name)) (void)open_node(path, name);
    }
    closedir(d);
}

bool Inputd::adopt_dds(int fd) {
    if (dds_ >= 0 || fd < 0) {
        if (fd >= 0) close(fd);
        return false;
    }
    const int fl = fcntl(fd, F_GETFL);
    if (fl < 0 || fcntl(fd, F_SETFL, fl | O_NONBLOCK) != 0) {
        close(fd);
        return false;
    }
    struct epoll_event ev;
    memset(&ev, 0, sizeof ev);
    ev.events = EPOLLIN | EPOLLRDHUP;
    ev.data.u32 = kDdsTag;
    if (epoll_ctl(ep_, EPOLL_CTL_ADD, fd, &ev) != 0) {
        close(fd);
        return false;
    }
    dds_ = fd;
    for (Dev& d : dev_)
        if (d.used) d.tr->reset();  // o DDS nao sabe de dedo nenhum
    return true;
}

bool Inputd::try_connect() {
    next_connect_ms_ = mono_ms() + cfg_.reconnect_ms;
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) return false;
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    if (strlen(cfg_.socket) >= sizeof sa.sun_path) {
        close(fd);
        return false;
    }
    memcpy(sa.sun_path, cfg_.socket, strlen(cfg_.socket));
    if (connect(fd, reinterpret_cast<struct sockaddr*>(&sa), sizeof sa) != 0) {
        close(fd);
        return false;
    }
    if (!adopt_dds(fd)) return false;
    log("inputd: dds conectado");
    return true;
}

void Inputd::drop_dds(const char* why) {
    if (dds_ < 0) return;
    (void)epoll_ctl(ep_, EPOLL_CTL_DEL, dds_, nullptr);
    close(dds_);
    dds_ = -1;
    next_connect_ms_ = mono_ms() + cfg_.reconnect_ms;
    for (Dev& d : dev_)
        if (d.used) d.tr->reset();
    if (why) {
        char m[120];
        snprintf(m, sizeof m, "inputd: dds desconectado (%s)", why);
        log(m);
    }
}

bool Inputd::send_in(const Msg& m, bool droppable) {
    if (dds_ < 0) return false;
    uint8_t b[kMsgMaxSize];
    size_t n = 0;
    if (!msg_encode(Chan::Input, m, Dir::ToServer, b, sizeof b, &n)) return false;
    for (;;) {
        const ssize_t r = send(dds_, b, n, MSG_DONTWAIT | MSG_NOSIGNAL);
        if (r == ssize_t(n)) {
            sent_++;
            return true;
        }
        if (r < 0 && errno == EINTR) continue;
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) && droppable) {
            lost_++;
            return false;
        }
        break;
    }
    // Perdeu um DOWN, UP, CANCEL ou tecla: o DDS ficaria com um dedo preso. Recomeca limpo.
    resets_++;
    drop_dds("evento perdido");
    return false;
}

void Inputd::touch(uint32_t id, uint32_t phase, uint32_t nx, uint32_t ny, uint64_t t_ns) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kInTouch;
    m.v[kInTouchId] = id;
    m.v[kInTouchPhase] = phase;
    m.v[kInTouchX] = nx;
    m.v[kInTouchY] = ny;
    m.v[kInTouchTime] = int64_t(t_ns > uint64_t(INT64_MAX) ? uint64_t(INT64_MAX) : t_ns);
    (void)send_in(m, phase == kTouchMove);
}

void Inputd::key(uint32_t code, uint32_t state, uint64_t t_ns) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = kInKey;
    m.v[kInKeyCode] = code;
    m.v[kInKeyState] = state;
    m.v[kInKeyTime] = int64_t(t_ns > uint64_t(INT64_MAX) ? uint64_t(INT64_MAX) : t_ns);
    (void)send_in(m, state == kKeyRepeat);
}

void Inputd::read_dev(uint32_t i) {
    for (int round = 0; round < 8; round++) {
        Dev& d = dev_[i];
        if (!d.used) return;
        struct input_event evs[kReadBatch];
        const ssize_t r = read(d.fd, evs, sizeof evs);
        if (r < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            remove_dev(i, strerror(errno));  // ENODEV: o dispositivo foi tirado
            return;
        }
        if (r == 0) {
            remove_dev(i, "fim");
            return;
        }
        const size_t n = size_t(r) / sizeof evs[0];
        for (size_t k = 0; k < n; k++) {
            const struct input_event& e = evs[k];
            const uint64_t t = d.mono ? uint64_t(e.time.tv_sec) * 1000000000ull + uint64_t(e.time.tv_usec) * 1000ull : now_ns();
            d.tr->feed(e.type, e.code, e.value, t);
            if (!dev_[i].used) return;
        }
        if (size_t(r) < sizeof evs) return;  // leu tudo o que havia
    }
}

int Inputd::step(int max_wait_ms) {
    if (ep_ < 0) return 0;
    const int64_t now = mono_ms();
    int64_t wait = -1;  // -1 = sem prazo
    auto lower = [&](int64_t w) {
        if (w < 0) w = 0;
        if (wait < 0 || w < wait) wait = w;
    };
    if (cfg_.rescan_ms > 0) lower(next_scan_ms_ - now);
    if (dds_ < 0) lower(next_connect_ms_ - now);
    if (max_wait_ms >= 0) lower(max_wait_ms);
    struct epoll_event ev[16];
    const int n = epoll_wait(ep_, ev, 16, int(wait));
    int handled = 0;
    for (int i = 0; i < n; i++) {
        handled++;
        if (ev[i].data.u32 == kDdsTag) {
            // o DDS nao manda nada: qualquer coisa que nao seja silencio e o fim da conexao
            char junk[64];
            const ssize_t r = recv(dds_, junk, sizeof junk, MSG_DONTWAIT);
            if (r == 0 || (r < 0 && errno != EAGAIN && errno != EINTR) || (ev[i].events & (EPOLLHUP | EPOLLERR | EPOLLRDHUP))) drop_dds("fechado pelo dds");
            continue;
        }
        if (ev[i].data.u32 < kMaxDevices) read_dev(ev[i].data.u32);
    }
    const int64_t t = mono_ms();
    if (cfg_.rescan_ms > 0 && t >= next_scan_ms_) {
        scan();
        next_scan_ms_ = t + cfg_.rescan_ms;
    }
    if (dds_ < 0 && t >= next_connect_ms_) (void)try_connect();
    return handled;
}

bool inputd_parse_args(int argc, char** argv, InputdConfig* cfg) {
    if (argc < 1 || argc > 3) return false;
    for (int i = 1; i < argc; i++)
        if (!argv[i][0]) return false;
    if (argc >= 2) cfg->dev_dir = argv[1];
    if (argc == 3) cfg->socket = argv[2];
    return true;
}

int inputd_run(const InputdConfig& cfg, const volatile sig_atomic_t* stop) {
    Inputd d(cfg);
    if (!d.start()) return 1;
    while (!*stop) d.step(1000);
    return 0;
}
