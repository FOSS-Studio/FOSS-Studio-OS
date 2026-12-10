// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "splash_draw.h"

bool splash_blit(uint8_t* fb, size_t fb_size, const FbGeometry& g, const SplashImage& img) {
    if (!fb || !img.rgb || g.w <= 0 || g.h <= 0 || img.w <= 0 || img.h <= 0) return false;
    if (g.bytes_pp < 3 || g.bytes_pp > 4 || g.stride < g.w * g.bytes_pp) return false;
    // a ultima linha desenhada tem que caber por inteiro
    if (size_t(g.stride) * size_t(g.h - 1) + size_t(g.w) * size_t(g.bytes_pp) > fb_size) return false;

    int ox = (g.w - img.w) / 2, oy = (g.h - img.h) / 2;
    if (ox < 0) ox = 0;
    if (oy < 0) oy = 0;
    const int dw = img.w < g.w ? img.w : g.w;
    const int dh = img.h < g.h ? img.h : g.h;
    for (int y = 0; y < dh; y++) {
        uint8_t* dst = fb + size_t(y + oy) * size_t(g.stride) + size_t(ox) * size_t(g.bytes_pp);
        const uint8_t* src = img.rgb + size_t(y) * size_t(img.w) * 3;
        for (int x = 0; x < dw; x++) {
            dst[0] = src[0];
            dst[1] = src[1];
            dst[2] = src[2];
            dst += g.bytes_pp;
            src += 3;
        }
    }
    return true;
}
