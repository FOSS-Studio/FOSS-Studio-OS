// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "ddsd.h"

#include "uidtab.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace {
constexpr int kMaxIdleMs = 2000;  // [P] teto da espera: o sinal de parada nunca fica mais que isso sem ser visto

CoreConfig core_cfg(const DdsConfig& c) { return CoreConfig{c.fb.w, c.fb.h, c.fb.refresh_mhz}; }
}  // namespace

Ddsd::Ddsd(const DdsConfig& cfg)
    : cfg_(cfg), clock_(cfg.clock ? cfg.clock : monotonic_ns), mem_(), core_(core_cfg(cfg), &mem_), scene_(cfg.fb.w, cfg.fb.h),
      comp_(core_, mem_, scene_, clock_), server_(core_, &comp_), back_(nullptr), back_stride_((cfg.fb.w * 4 + 63) / 64 * 64) {
    server_.set_clock(clock_);
    if (cfg.uid_fn) server_.set_uid_fn(cfg.uid_fn, cfg.uid_ctx);
}

Ddsd::~Ddsd() {
    server_.shutdown();
    free(back_);
}

void Ddsd::log(const char* msg) {
    if (cfg_.log_fd < 0) return;
    char line[160];
    const int n = snprintf(line, sizeof line, "%s\n", msg);
    if (n > 0 && write(cfg_.log_fd, line, size_t(n)) < 0) return;
}

bool Ddsd::start() {
    const FbInfo& f = cfg_.fb;
    if (!f.mem || f.w == 0 || f.h == 0 || f.stride < f.w * f.fmt.bpp / 8 || f.size < size_t(f.stride) * f.h) {
        log("dds: tela invalida");
        return false;
    }
    back_ = static_cast<uint8_t*>(calloc(size_t(back_stride_) * f.h, 1));
    if (!back_) {
        log("dds: sem memoria para o back buffer");
        return false;
    }
    if (!server_.listen_on(cfg_.socket_path)) {
        log("dds: nao consegui escutar no socket dos apps");
        return false;
    }
    if (cfg_.ctl_path && !server_.listen_ctl(cfg_.ctl_path, cfg_.appsd_uid)) {
        log("dds: nao consegui escutar no canal de controle");
        return false;
    }
    // A cena nasce toda suja: o primeiro quadro pinta a tela inteira (preto).
    return true;
}

int Ddsd::step(int max_wait_ms) {
    uint64_t now = clock_();
    int wait = comp_.wait_ms(now);
    if (max_wait_ms >= 0 && (wait < 0 || max_wait_ms < wait)) wait = max_wait_ms;
    const int handled = server_.poll(wait);
    now = clock_();
    if (comp_.due(now)) {
        Rect rects[kDamageMax];
        const uint32_t n = comp_.frame(now, back_, back_stride_, rects);
        fb_copy_rects(back_, back_stride_, cfg_.fb.mem, cfg_.fb.stride, rects, n, cfg_.fb.fmt);
        server_.run_actions();  // BUFFER_RELEASED e o que o nucleo gerou dentro do quadro
    }
    return handled;
}

bool dds_parse_args(int argc, char** argv, const char** fb_path, DdsConfig* cfg, const char** uids_path) {
    if (argc != 4 && argc != 5) return false;
    for (int i = 1; i < argc; i++)
        if (!argv[i][0]) return false;
    *fb_path = argv[1];
    cfg->socket_path = argv[2];
    cfg->ctl_path = argv[3];
    *uids_path = argc == 5 ? argv[4] : "/etc/uids";
    return true;
}

bool dds_resolve_appsd_uid(const char* uids_path, uint32_t* uid) {
    UidTable t;
    size_t bad = 0;
    if (uid_table_load(uids_path, &t, &bad) != UidTabError::Ok) return false;
    return uid_table_get(t, "appsd", uid);
}

int dds_run(const char* fb_path, const DdsConfig& base, const char* uids_path, const volatile sig_atomic_t* stop) {
    DdsConfig cfg = base;
    Fbdev fb;
    char msg[160];
    if (!fb.open_dev(fb_path)) {
        snprintf(msg, sizeof msg, "dds: nao abri %s: %s", fb_path, strerror(errno));
        if (cfg.log_fd >= 0 && write(cfg.log_fd, msg, strlen(msg)) > 0 && write(cfg.log_fd, "\n", 1) < 0) return 1;
        return 1;
    }
    cfg.fb = fb.info();
    if (!dds_resolve_appsd_uid(uids_path, &cfg.appsd_uid)) {
        cfg.appsd_uid = kDefaultAppsdUid;
        if (cfg.log_fd >= 0 && write(cfg.log_fd, "dds: sem 'appsd' em etc/uids, usando 1002\n", 41) < 0) return 1;
    }
    Ddsd d(cfg);
    if (!d.start()) return 1;
    const FbFormat& f = cfg.fb.fmt;
    snprintf(msg, sizeof msg, "dds: tela %ux%u %ubpp (r%u:%u g%u:%u b%u:%u) %u mHz", cfg.fb.w, cfg.fb.h, f.bpp, f.ro, f.rl, f.go, f.gl, f.bo, f.bl,
             cfg.fb.refresh_mhz);
    if (cfg.log_fd >= 0 && write(cfg.log_fd, msg, strlen(msg)) > 0 && write(cfg.log_fd, "\n", 1) < 0) return 1;
    while (!*stop) d.step(kMaxIdleMs);
    return 0;
}
