// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "drmout.h"

#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace {

constexpr uint32_t kMax = 16;       // conectores, CRTCs e encoders olhados
constexpr uint32_t kMaxModes = 64;
constexpr uint32_t kClips = 16;

int xioctl(int fd, unsigned long req, void* arg) {
    int r;
    do r = ioctl(fd, req, arg);
    while (r != 0 && (errno == EINTR || errno == EAGAIN));
    return r;
}
uint64_t ptr(const void* p) { return uint64_t(uintptr_t(p)); }

// CRTC do conector: o do encoder atual ou, se nao houver, o primeiro que algum encoder dele aceita.
uint32_t pick_crtc(int fd, const uint32_t* encoders, uint32_t nenc, const uint32_t* crtcs, uint32_t ncrtc) {
    for (uint32_t i = 0; i < nenc; i++) {
        drm_mode_get_encoder e;
        memset(&e, 0, sizeof e);
        e.encoder_id = encoders[i];
        if (xioctl(fd, DRM_IOCTL_MODE_GETENCODER, &e) != 0) continue;
        if (e.crtc_id) return e.crtc_id;
        for (uint32_t c = 0; c < ncrtc && c < 32; c++)
            if (e.possible_crtcs & (1u << c)) return crtcs[c];
    }
    return 0;
}

}  // namespace

bool Drmdev::open_dev(const char* path) {
    close_dev();
    fd_ = ::open(path, O_RDWR | O_CLOEXEC);
    if (fd_ < 0) return false;
    if (setup()) return true;
    const int e = errno;
    close_dev();
    errno = e;
    return false;
}

// O primeiro a abrir o card vira "master" sozinho; sem isso o SETCRTC volta EACCES.
bool Drmdev::setup() {
    uint32_t crtcs[kMax], conns[kMax], encs[kMax];
    drm_mode_card_res res;
    memset(&res, 0, sizeof res);
    if (xioctl(fd_, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0) return false;
    if (res.count_crtcs > kMax || res.count_connectors > kMax || res.count_encoders > kMax) {
        errno = ENOTSUP;
        return false;
    }
    res.crtc_id_ptr = ptr(crtcs);
    res.connector_id_ptr = ptr(conns);
    res.encoder_id_ptr = ptr(encs);
    res.count_fbs = 0;
    if (xioctl(fd_, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0) return false;

    drm_mode_modeinfo modes[kMaxModes];
    for (uint32_t k = 0; k < res.count_connectors; k++) {
        drm_mode_get_connector c;
        memset(&c, 0, sizeof c);
        c.connector_id = conns[k];
        if (xioctl(fd_, DRM_IOCTL_MODE_GETCONNECTOR, &c) != 0) continue;  // count_modes 0: o kernel sonda
        if (c.connection != 1 /* ligado */ || c.count_modes == 0 || c.count_modes > kMaxModes || c.count_encoders > kMax) continue;
        uint32_t cenc[kMax];
        const uint32_t nm = c.count_modes, ne = c.count_encoders;
        memset(&c, 0, sizeof c);
        c.connector_id = conns[k];
        c.count_modes = nm;
        c.modes_ptr = ptr(modes);
        c.count_encoders = ne;
        c.encoders_ptr = ptr(cenc);
        if (xioctl(fd_, DRM_IOCTL_MODE_GETCONNECTOR, &c) != 0 || c.count_modes == 0 || c.count_modes > nm) continue;
        const drm_mode_modeinfo* m = &modes[0];
        for (uint32_t i = 0; i < c.count_modes; i++)
            if (modes[i].type & DRM_MODE_TYPE_PREFERRED) { m = &modes[i]; break; }
        const uint32_t crtc = pick_crtc(fd_, cenc, c.count_encoders, crtcs, res.count_crtcs);
        if (!crtc) continue;

        drm_mode_create_dumb d;
        memset(&d, 0, sizeof d);
        d.width = m->hdisplay;
        d.height = m->vdisplay;
        d.bpp = 32;
        if (xioctl(fd_, DRM_IOCTL_MODE_CREATE_DUMB, &d) != 0) return false;
        handle_ = d.handle;
        drm_mode_fb_cmd f;
        memset(&f, 0, sizeof f);
        f.width = d.width;
        f.height = d.height;
        f.pitch = d.pitch;
        f.bpp = 32;
        f.depth = 24;  // XRGB8888: BGRX na memoria, o mesmo do back buffer
        f.handle = d.handle;
        if (xioctl(fd_, DRM_IOCTL_MODE_ADDFB, &f) != 0) return false;
        fb_id_ = f.fb_id;
        drm_mode_map_dumb md;
        memset(&md, 0, sizeof md);
        md.handle = d.handle;
        if (xioctl(fd_, DRM_IOCTL_MODE_MAP_DUMB, &md) != 0) return false;
        void* mem = mmap(nullptr, d.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, off_t(md.offset));
        if (mem == MAP_FAILED) return false;
        info_.mem = static_cast<uint8_t*>(mem);
        info_.size = d.size;
        info_.w = d.width;
        info_.h = d.height;
        info_.stride = d.pitch;
        info_.fmt = FbFormat{32, 16, 8, 8, 8, 0, 8};
        const uint64_t total = uint64_t(m->htotal) * m->vtotal;
        const uint64_t mhz = total ? uint64_t(m->clock) * 1000000 / total : 0;  // clock em kHz
        info_.refresh_mhz = (mhz < 20000 || mhz > 240000) ? 60000 : uint32_t(mhz);
        memset(info_.mem, 0, info_.size);

        crtc_ = crtc;
        conn_ = conns[k];
        static_assert(sizeof(drm_mode_modeinfo) == sizeof(mode_), "tamanho do modo");
        memcpy(mode_, m, sizeof mode_);
        return show(fb_id_);
    }
    errno = ENODEV;
    return false;
}

bool Drmdev::add_fb(uint32_t handle, uint32_t pitch, uint32_t* fb_id) {
    drm_mode_fb_cmd f;
    memset(&f, 0, sizeof f);
    f.width = info_.w;
    f.height = info_.h;
    f.pitch = pitch;
    f.bpp = 32;
    f.depth = 24;
    f.handle = handle;
    if (xioctl(fd_, DRM_IOCTL_MODE_ADDFB, &f) != 0) return false;
    *fb_id = f.fb_id;
    return true;
}

bool Drmdev::show(uint32_t fb_id) {
    drm_mode_crtc set;
    memset(&set, 0, sizeof set);
    set.crtc_id = crtc_;
    set.fb_id = fb_id;
    uint32_t conn = conn_;
    set.set_connectors_ptr = ptr(&conn);
    set.count_connectors = 1;
    memcpy(&set.mode, mode_, sizeof mode_);
    set.mode_valid = 1;
    return xioctl(fd_, DRM_IOCTL_MODE_SETCRTC, &set) == 0;
}

bool Drmdev::flush(const Rect* r, uint32_t n) {
    if (fd_ < 0) return false;
    drm_clip_rect clips[kClips];
    uint32_t m = 0;
    for (uint32_t i = 0; i < n && m < kClips; i++) {
        if (rect_empty(r[i])) continue;
        clips[m++] = drm_clip_rect{uint16_t(r[i].x0), uint16_t(r[i].y0), uint16_t(r[i].x1), uint16_t(r[i].y1)};
    }
    if (m == 0) return true;
    drm_mode_fb_dirty_cmd d;
    memset(&d, 0, sizeof d);
    d.fb_id = fb_id_;
    d.num_clips = m;
    d.clips_ptr = ptr(clips);
    return xioctl(fd_, DRM_IOCTL_MODE_DIRTYFB, &d) == 0 || errno == ENOSYS;
}

void Drmdev::close_dev() {
    if (info_.mem) munmap(info_.mem, info_.size);
    if (fd_ >= 0) ::close(fd_);  // o kernel solta o fb e o buffer, e o console volta a tela
    fd_ = -1;
    handle_ = fb_id_ = 0;
    info_ = FbInfo{};
}
