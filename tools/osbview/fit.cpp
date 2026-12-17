// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "fit.h"

#include <string.h>

Fit fit_make(uint32_t fw, uint32_t fh, uint32_t ww, uint32_t wh) {
    Fit f;
    f.fw = fw;
    f.fh = fh;
    f.ww = ww;
    f.wh = wh;
    if (!fw || !fh || !ww || !wh) return f;
    if (uint64_t(ww) * fh <= uint64_t(wh) * fw) {
        f.dw = ww;
        f.dh = uint32_t(uint64_t(fh) * ww / fw);
    } else {
        f.dh = wh;
        f.dw = uint32_t(uint64_t(fw) * wh / fh);
    }
    if (!f.dw) f.dw = 1;
    if (!f.dh) f.dh = 1;
    f.dx = int32_t((ww - f.dw) / 2);
    f.dy = int32_t((wh - f.dh) / 2);
    return f;
}

void fit_to_guest(const Fit& f, int32_t wx, int32_t wy, int32_t* gx, int32_t* gy) {
    if (!f.dw || !f.dh) {
        *gx = *gy = 0;
        return;
    }
    int64_t x = int64_t(wx) - f.dx, y = int64_t(wy) - f.dy;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= int64_t(f.dw)) x = int64_t(f.dw) - 1;
    if (y >= int64_t(f.dh)) y = int64_t(f.dh) - 1;
    *gx = int32_t(x * f.fw / f.dw);
    *gy = int32_t(y * f.fh / f.dh);
}

DRect fit_dest_rect(const Fit& f, uint32_t gx, uint32_t gy, uint32_t gw, uint32_t gh) {
    DRect r{0, 0, 0, 0};
    if (!f.fw || !f.fh || !f.dw || !f.dh) return r;
    const uint64_t x1 = uint64_t(gx) + gw, y1 = uint64_t(gy) + gh;
    r.x0 = f.dx + int32_t(uint64_t(gx) * f.dw / f.fw);
    r.y0 = f.dy + int32_t(uint64_t(gy) * f.dh / f.fh);
    r.x1 = f.dx + int32_t((x1 * f.dw + f.fw - 1) / f.fw);
    r.y1 = f.dy + int32_t((y1 * f.dh + f.fh - 1) / f.fh);
    const int32_t mx = f.dx + int32_t(f.dw), my = f.dy + int32_t(f.dh);
    if (r.x1 > mx) r.x1 = mx;
    if (r.y1 > my) r.y1 = my;
    return r;
}

void fit_render(const Fit& f, const uint8_t* src, uint32_t sstride, uint8_t* out, uint32_t ostride, DRect dr) {
    if (dr.x0 < 0) dr.x0 = 0;
    if (dr.y0 < 0) dr.y0 = 0;
    if (dr.x1 > int32_t(f.ww)) dr.x1 = int32_t(f.ww);
    if (dr.y1 > int32_t(f.wh)) dr.y1 = int32_t(f.wh);
    if (dr.x0 >= dr.x1 || dr.y0 >= dr.y1) return;
    for (int32_t y = dr.y0; y < dr.y1; y++) {
        uint8_t* row = out + size_t(y) * ostride;
        const bool in_y = f.dw && y >= f.dy && y < f.dy + int32_t(f.dh);
        const uint8_t* srow = nullptr;
        if (in_y) srow = src + size_t(uint64_t(y - f.dy) * f.fh / f.dh) * sstride;
        for (int32_t x = dr.x0; x < dr.x1; x++) {
            uint8_t* o = row + size_t(x) * 4;
            if (in_y && x >= f.dx && x < f.dx + int32_t(f.dw)) {
                memcpy(o, srow + size_t(uint64_t(x - f.dx) * f.fw / f.dw) * 4, 4);
            } else {
                o[0] = o[1] = o[2] = 0;
                o[3] = 0;
            }
        }
    }
}
