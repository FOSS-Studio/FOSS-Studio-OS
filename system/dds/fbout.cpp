// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "fbout.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "fbout supoe little-endian"
#endif

static bool chan_ok(const fb_bitfield& c, uint32_t bpp) {
    return c.length >= 1 && c.length <= 8 && c.offset + c.length <= bpp && c.msb_right == 0;
}
static uint32_t mask_of(uint32_t off, uint32_t len) { return ((1u << len) - 1) << off; }

bool fb_format_from(const fb_var_screeninfo& v, const fb_fix_screeninfo& f, FbInfo* out) {
    if (f.visual != FB_VISUAL_TRUECOLOR || v.nonstd != 0 || v.grayscale != 0) return false;
    const uint32_t bpp = v.bits_per_pixel;
    if (bpp != 16 && bpp != 24 && bpp != 32) return false;
    if (!chan_ok(v.red, bpp) || !chan_ok(v.green, bpp) || !chan_ok(v.blue, bpp)) return false;
    const uint32_t mr = mask_of(v.red.offset, v.red.length), mg = mask_of(v.green.offset, v.green.length),
                   mb = mask_of(v.blue.offset, v.blue.length);
    if ((mr & mg) || (mr & mb) || (mg & mb)) return false;
    if (v.xres == 0 || v.yres == 0 || v.xres > 16384 || v.yres > 16384) return false;
    if (v.xoffset != 0 || v.yoffset != 0) return false;  // sem pan: a tela comeca no byte 0
    const uint64_t row = uint64_t(v.xres) * (bpp / 8);
    if (f.line_length < row || f.line_length > (1u << 20)) return false;
    if (f.smem_len < uint64_t(f.line_length) * v.yres) return false;
    out->w = v.xres;
    out->h = v.yres;
    out->stride = f.line_length;
    out->fmt = FbFormat{bpp, uint8_t(v.red.offset), uint8_t(v.red.length), uint8_t(v.green.offset), uint8_t(v.green.length),
                        uint8_t(v.blue.offset), uint8_t(v.blue.length)};
    out->refresh_mhz = fb_refresh_mhz(v);
    out->mem = nullptr;
    out->size = size_t(f.line_length) * v.yres;
    return true;
}

uint32_t fb_refresh_mhz(const fb_var_screeninfo& v) {
    if (v.pixclock == 0) return 60000;
    const uint64_t ht = uint64_t(v.xres) + v.left_margin + v.right_margin + v.hsync_len;
    const uint64_t vt = uint64_t(v.yres) + v.upper_margin + v.lower_margin + v.vsync_len;
    const uint64_t den = uint64_t(v.pixclock) * ht * vt;  // ps por quadro
    if (den == 0) return 60000;
    const uint64_t mhz = 1000000000000000ull / den;  // 1e15 / ps = mHz
    return (mhz < 20000 || mhz > 240000) ? 60000 : uint32_t(mhz);
}

static inline uint32_t swap_rb(uint32_t p) { return (p & 0xFF00FF00u) | ((p >> 16) & 0xFFu) | ((p & 0xFFu) << 16); }

void fb_copy_rects_generic(const uint8_t* back, uint32_t back_stride, uint8_t* fb, uint32_t fb_stride, const Rect* r, uint32_t n, const FbFormat& f) {
    const uint32_t bytes = f.bpp / 8;
    const uint32_t rs = 8 - f.rl, gs = 8 - f.gl, bs = 8 - f.bl;
    for (uint32_t i = 0; i < n; i++) {
        if (rect_empty(r[i])) continue;
        for (int32_t y = r[i].y0; y < r[i].y1; y++) {
            const uint8_t* s = back + size_t(y) * back_stride + size_t(r[i].x0) * 4;
            uint8_t* d = fb + size_t(y) * fb_stride + size_t(r[i].x0) * bytes;
            for (int32_t x = r[i].x0; x < r[i].x1; x++, s += 4, d += bytes) {
                uint32_t p;
                memcpy(&p, s, 4);
                const uint32_t b = p & 0xFF, g = (p >> 8) & 0xFF, rr = (p >> 16) & 0xFF;
                const uint32_t o = ((rr >> rs) << f.ro) | ((g >> gs) << f.go) | ((b >> bs) << f.bo);
                for (uint32_t k = 0; k < bytes; k++) d[k] = uint8_t(o >> (8 * k));
            }
        }
    }
}

void fb_copy_rects(const uint8_t* back, uint32_t back_stride, uint8_t* fb, uint32_t fb_stride, const Rect* r, uint32_t n, const FbFormat& f) {
    const bool wide = f.bpp == 32 && f.rl == 8 && f.gl == 8 && f.bl == 8 && f.go == 8;
    if (wide && f.ro == 16 && f.bo == 0) {
        copy_rects(back, back_stride, fb, fb_stride, r, n);
        return;
    }
    if (wide && f.ro == 0 && f.bo == 16) {
        for (uint32_t i = 0; i < n; i++) {
            if (rect_empty(r[i])) continue;
            for (int32_t y = r[i].y0; y < r[i].y1; y++) {
                const uint8_t* s = back + size_t(y) * back_stride + size_t(r[i].x0) * 4;
                uint8_t* d = fb + size_t(y) * fb_stride + size_t(r[i].x0) * 4;
                for (int32_t x = r[i].x0; x < r[i].x1; x++, s += 4, d += 4) {
                    uint32_t p;
                    memcpy(&p, s, 4);
                    p = swap_rb(p);
                    memcpy(d, &p, 4);
                }
            }
        }
        return;
    }
    fb_copy_rects_generic(back, back_stride, fb, fb_stride, r, n, f);
}

bool Fbdev::open_dev(const char* path) {
    close_dev();
    const int fd = ::open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) return false;
    fb_var_screeninfo v;
    fb_fix_screeninfo f;
    memset(&v, 0, sizeof v);
    memset(&f, 0, sizeof f);
    FbInfo in;
    memset(&in, 0, sizeof in);
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) != 0 || ioctl(fd, FBIOGET_FSCREENINFO, &f) != 0) {
        const int e = errno;
        ::close(fd);
        errno = e;
        return false;
    }
    if (!fb_format_from(v, f, &in)) {
        ::close(fd);
        errno = ENOTSUP;
        return false;
    }
    void* m = mmap(nullptr, in.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (m == MAP_FAILED) {
        const int e = errno;
        ::close(fd);
        errno = e;
        return false;
    }
    in.mem = static_cast<uint8_t*>(m);
    fd_ = fd;
    info_ = in;
    return true;
}

void Fbdev::close_dev() {
    if (info_.mem) munmap(info_.mem, info_.size);
    if (fd_ >= 0) ::close(fd_);
    fd_ = -1;
    info_ = FbInfo{};
}
