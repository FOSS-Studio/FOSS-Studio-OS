// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "ddsd.h"

#include "drmout.h"
#ifdef DDS_GL
#include "glcomp.h"
#endif
#include "uidtab.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

namespace {
constexpr int kMaxIdleMs = 2000;  // [P] teto da espera: o sinal de parada nunca fica mais que isso sem ser visto

CoreConfig core_cfg(const DdsConfig& c) { return CoreConfig{c.fb.w, c.fb.h, c.fb.refresh_mhz, 0, 0, c.nav_h}; }

long page_faults() {  // desta thread; escrever numa pagina protegida do fb conta aqui
    struct rusage u;
    return getrusage(RUSAGE_THREAD, &u) == 0 ? u.ru_minflt + u.ru_majflt : 0;
}
}  // namespace

Ddsd::Ddsd(const DdsConfig& cfg)
    : nseen_(0), cfg_(cfg), clock_(cfg.clock ? cfg.clock : monotonic_ns), mem_(), core_(core_cfg(cfg), &mem_), scene_(cfg.fb.w, cfg.fb.h),
      comp_(core_, mem_, scene_, clock_), server_(core_, &comp_), router_(core_, scene_, &server_), touch_up_ns_(0), back_(nullptr), back_stride_((cfg.fb.w * 4 + 63) / 64 * 64) {
    comp_.set_renderer(cfg_.gpu);
    server_.set_clock(clock_);
    if (cfg.uid_fn) server_.set_uid_fn(cfg.uid_fn, cfg.uid_ctx);
    server_.set_input_handler(this);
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

const char* Ddsd::since_touch(char* out, size_t cap) {
    constexpr uint64_t kRecentNs = 30000000000ull;  // [P] depois disso o fato ja nao e efeito do toque
    const uint64_t now = clock_();
    out[0] = 0;
    if (touch_up_ns_ && now >= touch_up_ns_ && now - touch_up_ns_ <= kRecentNs)
        snprintf(out, cap, ", %llu ms apos o toque", (unsigned long long)((now - touch_up_ns_) / 1000000));
    return out;
}

void Ddsd::watch_windows() {
    if (cfg_.log_fd < 0) return;
    uint32_t ids[kSeen], uids[kSeen];
    const uint32_t n = core_.list_windows(ids, uids, kSeen);
    char l[160], t[48];
    for (uint32_t k = 0; k < n; k++) {
        Seen* s = nullptr;
        for (uint32_t j = 0; j < nseen_; j++)
            if (seen_[j].id == ids[k]) s = &seen_[j];
        if (!s) {
            if (nseen_ >= kSeen) continue;
            s = &seen_[nseen_++];
            *s = Seen{ids[k], -1, false};
            snprintf(l, sizeof l, "dds: janela %u criada (uid %u)%s", unsigned(ids[k]), unsigned(uids[k]), since_touch(t, sizeof t));
            log(l);
        }
        const int st = core_.wstate_of(ids[k]);
        if (st != s->state) {
            s->state = st;
            snprintf(l, sizeof l, "dds: janela %u %s", unsigned(ids[k]), st == kWinLive ? "viva" : st == kWinReclaiming ? "recolhendo" : "recolhida");
            log(l);
        }
        const bool shown = core_.shown_handle(ids[k]) != 0;
        if (shown != s->shown) {
            s->shown = shown;
            if (shown) {
                snprintf(l, sizeof l, "dds: janela %u mostrou um quadro (quadros do dds: %llu)%s", unsigned(ids[k]), (unsigned long long)comp_.frames(),
                         since_touch(t, sizeof t));
                log(l);
            }
        }
    }
    for (uint32_t j = 0; j < nseen_;) {  // sumiu da lista: foi fechada
        bool alive = false;
        for (uint32_t k = 0; k < n; k++) alive = alive || ids[k] == seen_[j].id;
        if (alive) { j++; continue; }
        snprintf(l, sizeof l, "dds: janela %u fechada%s", unsigned(seen_[j].id), since_touch(t, sizeof t));
        log(l);
        seen_[j] = seen_[--nseen_];
    }
}

bool Ddsd::app_shown() const {
    uint32_t ids[kSeen], uids[kSeen];
    const uint32_t n = core_.list_windows(ids, uids, kSeen);
    for (uint32_t k = 0; k < n; k++)
        if (core_band_for(uids[k]) == kAppBand && core_.shown_handle(ids[k]) != 0) return true;
    return false;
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
    if (cfg_.input_path && !server_.listen_input(cfg_.input_path, cfg_.inputd_uid)) {
        log("dds: nao consegui escutar no canal de entrada");
        return false;
    }
    // A cena nasce toda suja: o primeiro quadro pinta a tela inteira (preto).
    if (cfg_.boot_anim && !boot_.start(scene_, clock_())) log("dds: sem memoria para a tela de boot");
    return true;
}

void Ddsd::on_input(const Msg& m) {
    if (m.type == kInTouch && uint32_t(m.v[kInTouchPhase]) == kTouchUp) {
        touch_up_ns_ = clock_();
        log("dds: toque solto");  // o console tem a hora: e o comeco da medida (R-009)
    }
    if (m.type == kInTouch)
        router_.on_touch(uint32_t(m.v[kInTouchId]), uint32_t(m.v[kInTouchPhase]), uint32_t(m.v[kInTouchX]), uint32_t(m.v[kInTouchY]),
                         uint64_t(m.v[kInTouchTime]));
    else if (m.type == kInKey)
        router_.on_key(uint32_t(m.v[kInKeyCode]), uint32_t(m.v[kInKeyState]), uint64_t(m.v[kInKeyTime]));
}

int Ddsd::step(int max_wait_ms) {
    uint64_t now = clock_();
    int wait = comp_.wait_ms(now);
    const int rwait = router_.wait_ms(now);  // MOVE guardados esperando o proximo periodo
    if (rwait >= 0 && (wait < 0 || rwait < wait)) wait = rwait;
    if (boot_.active()) {
        const int bwait = boot_.wait_ms(now, app_shown());
        if (wait < 0 || bwait < wait) wait = bwait;
    }
    if (max_wait_ms >= 0 && (wait < 0 || max_wait_ms < wait)) wait = max_wait_ms;
    const int handled = server_.poll(wait);
    now = clock_();
    if (router_.pending()) {
        router_.flush(now);
        server_.run_actions();
    }
    if (boot_.active()) boot_.advance(scene_, now, app_shown());
    if (comp_.due(now)) {
        Rect rects[kDamageMax];
        const uint64_t t0 = clock_();
        const bool was_gpu = comp_.on_gpu();
        const uint32_t n = comp_.frame(now, back_, back_stride_, rects);
        const uint64_t t1 = clock_();
        const long f0 = page_faults();
        if (was_gpu && !comp_.on_gpu()) {
            log("dds: o GL falhou; compondo na CPU");
            if (cfg_.gpu_lost) cfg_.gpu_lost(cfg_.flush_ctx);
        }
        const bool gpu = comp_.on_gpu();  // na GPU o quadro ja esta na tela: nada a copiar nem enviar
        if (!gpu) fb_copy_rects(back_, back_stride_, cfg_.fb.mem, cfg_.fb.stride, rects, n, cfg_.fb.fmt);
        const long faults = page_faults() - f0;
        const uint64_t t2 = clock_();
        if (!gpu && cfg_.flush && !cfg_.flush(cfg_.flush_ctx, rects, n) && !flush_failed_) {
            flush_failed_ = true;
            log("dds: o DRM recusou o quadro (DIRTYFB)");
        }
        const uint64_t t3 = clock_();
        uint64_t area = 0;
        for (uint32_t i = 0; i < n; i++)
            if (!rect_empty(rects[i])) area += uint64_t(rects[i].x1 - rects[i].x0) * uint64_t(rects[i].y1 - rects[i].y0);
        // so os quadros grandes (meia tela ou mais): os pequenos encheriam o console e pesariam na medida
        if (area * 2 >= uint64_t(cfg_.fb.w) * cfg_.fb.h) {
            char l[160];
            snprintf(l, sizeof l, "dds: quadro %llu: compor %llu ms, copiar %llu ms, enviar %llu ms (%llu px, %ld falhas de pagina)", (unsigned long long)comp_.frames(),
                     (unsigned long long)((t1 - t0) / 1000000), (unsigned long long)((t2 - t1) / 1000000), (unsigned long long)((t3 - t2) / 1000000), (unsigned long long)area, faults);
            log(l);
        }
        server_.run_actions();  // BUFFER_RELEASED e o que o nucleo gerou dentro do quadro
    }
    router_.sync_text();  // teclado na tela: depois dos eventos e do quadro deste turno
    server_.run_actions();
    watch_windows();
    return handled;
}

bool dds_parse_args(int argc, char** argv, const char** fb_path, DdsConfig* cfg, const char** uids_path) {
    if (argc < 4 || argc > 6) return false;
    for (int i = 1; i < argc; i++)
        if (!argv[i][0]) return false;
    *fb_path = argv[1];
    cfg->socket_path = argv[2];
    cfg->ctl_path = argv[3];
    cfg->input_path = argc >= 5 ? argv[4] : nullptr;
    *uids_path = argc == 6 ? argv[5] : "/etc/uids";
    return true;
}

bool dds_resolve_uid(const char* uids_path, const char* name, uint32_t* uid) {
    UidTable t;
    size_t bad = 0;
    if (uid_table_load(uids_path, &t, &bad) != UidTabError::Ok) return false;
    return uid_table_get(t, name, uid);
}

bool dds_resolve_appsd_uid(const char* uids_path, uint32_t* uid) { return dds_resolve_uid(uids_path, "appsd", uid); }

int dds_run(const char* fb_path, const DdsConfig& base, const char* uids_path, const volatile sig_atomic_t* stop) {
    DdsConfig cfg = base;
    Fbdev fb;
    Drmdev drm;
    char msg[200];
    const char* used = nullptr;
    char list[160];
    snprintf(list, sizeof list, "%s", fb_path);
    char* save = nullptr;
    for (char* p = strtok_r(list, ",", &save); p && !used; p = strtok_r(nullptr, ",", &save)) {
        const bool is_drm = strncmp(p, "/dev/dri/", 9) == 0;
        if (is_drm ? drm.open_dev(p) : fb.open_dev(p)) {
            used = p;
            cfg.fb = is_drm ? drm.info() : fb.info();
            if (is_drm) {
                cfg.flush = [](void* d, const Rect* r, uint32_t n) { return static_cast<Drmdev*>(d)->flush(r, n); };
                cfg.flush_ctx = &drm;
            }
            snprintf(msg, sizeof msg, "dds: saida %s (%s)", is_drm ? "DRM" : "fbdev", p);
        } else {
            snprintf(msg, sizeof msg, "dds: nao abri %s: %s", p, strerror(errno));
        }
        if (cfg.log_fd >= 0 && write(cfg.log_fd, msg, strlen(msg)) > 0 && write(cfg.log_fd, "\n", 1) < 0) return 1;
    }
    if (!used) return 1;
    if (!dds_resolve_appsd_uid(uids_path, &cfg.appsd_uid)) {
        cfg.appsd_uid = kDefaultAppsdUid;
        if (cfg.log_fd >= 0 && write(cfg.log_fd, "dds: sem 'appsd' em etc/uids, usando 1002\n", 41) < 0) return 1;
    }
    if (cfg.input_path && !dds_resolve_uid(uids_path, "inputd", &cfg.inputd_uid)) {
        cfg.inputd_uid = kDefaultInputdUid;
        static const char kNoInputd[] = "dds: sem 'inputd' em etc/uids, usando 1001\n";
        if (cfg.log_fd >= 0 && write(cfg.log_fd, kNoInputd, sizeof kNoInputd - 1) < 0) return 1;
    }
#ifdef DDS_GL
    static GlComp gl;
    if (cfg.flush) {  // so com o DRM aberto
        if (gl.open(drm)) {
            cfg.gpu = &gl;
            cfg.gpu_lost = [](void* d) { static_cast<Drmdev*>(d)->restore(); };
            snprintf(msg, sizeof msg, "dds: compondo na GPU: %s", gl.name());
        } else {
            snprintf(msg, sizeof msg, "dds: sem GL (%s); compondo na CPU", gl.why());
            drm.restore();
        }
        if (cfg.log_fd >= 0 && write(cfg.log_fd, msg, strlen(msg)) > 0 && write(cfg.log_fd, "\n", 1) < 0) return 1;
    }
#endif
    cfg.nav_h = nav_height_for(cfg.fb.h);
    cfg.boot_anim = true;
    Ddsd d(cfg);
    if (!d.start()) return 1;
    const FbFormat& f = cfg.fb.fmt;
    snprintf(msg, sizeof msg, "dds: tela %ux%u %ubpp (r%u:%u g%u:%u b%u:%u) %u mHz", cfg.fb.w, cfg.fb.h, f.bpp, f.ro, f.rl, f.go, f.gl, f.bo, f.bl,
             cfg.fb.refresh_mhz);
    if (cfg.log_fd >= 0 && write(cfg.log_fd, msg, strlen(msg)) > 0 && write(cfg.log_fd, "\n", 1) < 0) return 1;
    while (!*stop) d.step(kMaxIdleMs);
    return 0;
}
