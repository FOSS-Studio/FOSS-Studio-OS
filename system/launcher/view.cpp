// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "view.h"

#include <math.h>
#include <string.h>

namespace {

void blend(uint8_t* d, uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    const uint32_t ia = 255 - a;
    d[0] = uint8_t((b * a + d[0] * ia + 127) / 255);
    d[1] = uint8_t((g * a + d[1] * ia + 127) / 255);
    d[2] = uint8_t((r * a + d[2] * ia + 127) / 255);
    d[3] = uint8_t(a + (d[3] * ia + 127) / 255);
}

// n pixels BGRA iguais, uma palavra por pixel (o QEMU sem KVM paga caro por byte escrito).
void fill_row(uint8_t* row, size_t n, uint32_t argb) {
    static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "fill_row supoe little-endian");
    for (size_t i = 0; i < n; i++) memcpy(row + i * 4, &argb, 4);
}

void background(const Surface& s) {
    for (uint32_t y = 0; y < s.h; y++) {
        const uint32_t t = s.h > 1 ? y * 255 / (s.h - 1) : 0;
        const uint8_t r = uint8_t(0x16 + (0x0a - 0x16) * int(t) / 255), g = uint8_t(0x1b + (0x0d - 0x1b) * int(t) / 255),
                      b = uint8_t(0x2e + (0x17 - 0x2e) * int(t) / 255);
        fill_row(s.px + size_t(y) * s.stride, s.w, 0xFF000000u | uint32_t(r) << 16 | uint32_t(g) << 8 | b);
    }
}

// A primeira letra do nome (ASCII em maiuscula) como texto de 1 caractere.
void initial(const char* name, char out[8]) {
    size_t i = 0;
    int cp = 0;
    while ((cp = utf8_next(name, &i)) != 0 && (cp < 0x21 || cp == 0x7f)) {}
    if (cp == 0) { strcpy(out, "?"); return; }
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    size_t k = 0;
    if (cp < 0x80) out[k++] = char(cp);
    else if (cp < 0x800) { out[k++] = char(0xC0 | (cp >> 6)); out[k++] = char(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { out[k++] = char(0xE0 | (cp >> 12)); out[k++] = char(0x80 | ((cp >> 6) & 0x3F)); out[k++] = char(0x80 | (cp & 0x3F)); }
    else { out[k++] = char(0xF0 | (cp >> 18)); out[k++] = char(0x80 | ((cp >> 12) & 0x3F)); out[k++] = char(0x80 | ((cp >> 6) & 0x3F)); out[k++] = char(0x80 | (cp & 0x3F)); }
    out[k] = 0;
}

}  // namespace

uint32_t icon_color(uint32_t uid) {
    // matiz por uid (passo "dourado" para uids vizinhos ficarem longe), saturacao e brilho fixos
    const float h = fmodf(float(uid) * 0.61803398f, 1.0f) * 6.0f;
    const float sat = 0.55f, val = 0.80f;
    const int i = int(h);
    const float f = h - float(i);
    const float p = val * (1 - sat), q = val * (1 - sat * f), t = val * (1 - sat * (1 - f));
    float r = val, g = t, b = p;
    switch (i % 6) {
        case 0: r = val; g = t; b = p; break;
        case 1: r = q; g = val; b = p; break;
        case 2: r = p; g = val; b = t; break;
        case 3: r = p; g = q; b = val; break;
        case 4: r = t; g = p; b = val; break;
        default: r = val; g = p; b = q; break;
    }
    return (uint32_t(r * 255) << 16) | (uint32_t(g * 255) << 8) | uint32_t(b * 255);
}

void fill_round_rect(const Surface& s, int x, int y, int w, int h, int r, uint32_t rgb, uint32_t alpha) {
    if (!s.px || w <= 0 || h <= 0 || alpha == 0) return;
    if (alpha > 255) alpha = 255;
    if (r < 0) r = 0;
    if (r > w / 2) r = w / 2;
    if (r > h / 2) r = h / 2;
    const int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    const int64_t x1e = int64_t(x) + w, y1e = int64_t(y) + h;
    const int x1 = x1e > int64_t(s.w) ? int(s.w) : int(x1e), y1 = y1e > int64_t(s.h) ? int(s.h) : int(y1e);
    const uint32_t cr = (rgb >> 16) & 255, cg = (rgb >> 8) & 255, cb = rgb & 255;
    for (int py = y0; py < y1; py++) {
        uint8_t* row = s.px + size_t(py) * s.stride;
        // fora dos cantos e opaco: o resultado e a propria cor, sem conta por pixel
        const bool corner_row = py - y < r || py - y >= h - r;
        int plain0 = corner_row ? x + r : x, plain1 = corner_row ? x + w - r : x + w;
        if (plain0 < x0) plain0 = x0;
        if (plain1 > x1) plain1 = x1;
        if (alpha != 255 || plain1 < plain0) plain0 = plain1 = x1;
        else fill_row(row + size_t(plain0) * 4, size_t(plain1 - plain0), 0xFF000000u | rgb);
        for (int px = x0; px < x1; px++) {
            if (px == plain0 && plain0 < plain1) px = plain1;
            if (px >= x1) break;
            // distancia ao centro do canto mais proximo, so nos cantos
            const int lx = px - x, ly = py - y;
            float cov = 1.0f;
            const int cx = lx < r ? r : (lx >= w - r ? w - r - 1 : lx);
            const int cy = ly < r ? r : (ly >= h - r ? h - r - 1 : ly);
            if ((lx < r || lx >= w - r) && (ly < r || ly >= h - r)) {  // so no canto
                const float dx = float(lx - cx), dy = float(ly - cy);
                const float d = sqrtf(dx * dx + dy * dy);
                cov = float(r) + 0.5f - d;
                cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
            }
            const uint32_t a = uint32_t(cov * float(alpha) + 0.5f);
            if (a) blend(row + size_t(px) * 4, cr, cg, cb, a);
        }
    }
}

void draw_home(const Surface& s, Font& font, const AppEntry* apps, size_t n, const GridLayout& g, int32_t scroll, int32_t pressed) {
    if (!s.px || s.w == 0 || s.h == 0) return;
    background(s);
    if (n == 0 || g.cols == 0) {
        const int px = s.h / 22 < 14 ? 14 : int(s.h / 22);
        const char* msg = "Nenhum app instalado";
        const int w = font.measure(msg, px);
        font.draw(s, (int(s.w) - w) / 2, int(s.h) / 2 - px, px, 0xA8B0C8, 255, msg, int(s.w));
        return;
    }
    const int64_t count = int64_t(n) < int64_t(g.count) ? int64_t(n) : int64_t(g.count);
    for (int64_t i = 0; i < count; i++) {
        int32_t cx, cy, cw, ch;
        if (!grid_cell_rect(g, uint32_t(i), scroll, &cx, &cy, &cw, &ch)) break;
        if (cy + ch <= 0) continue;
        if (cy >= int32_t(s.h)) break;  // as linhas seguintes tambem estao fora
        const int icon = (cw * 62 / 100 < ch * 55 / 100) ? cw * 62 / 100 : ch * 55 / 100;
        const int ix = cx + (cw - icon) / 2, iy = cy + ch / 10;
        if (i == pressed) fill_round_rect(s, cx + 4, cy + 2, cw - 8, ch - 4, icon / 4, 0xFFFFFF, 40);
        fill_round_rect(s, ix, iy, icon, icon, icon / 4, icon_color(apps[i].uid), 255);
        if (!font.loaded()) continue;
        char ini[8];
        initial(apps[i].name, ini);
        const int ipx = icon * 45 / 100;
        const int iw = font.measure(ini, ipx);
        font.draw(s, ix + (icon - iw) / 2, iy + (icon - font.line_height(ipx)) / 2, ipx, 0xFFFFFF, 235, ini, icon);
        int lpx = cw / 10;
        if (lpx < 12) lpx = 12;
        if (lpx > 24) lpx = 24;
        const int maxw = cw - 12;
        char shown[kBgNameField];
        memcpy(shown, apps[i].name, sizeof shown);
        shown[sizeof shown - 1] = 0;
        const int w = font.measure(shown, lpx);
        const int dw = w < maxw ? w : maxw;
        font.draw(s, cx + (cw - dw) / 2, iy + icon + ch / 14, lpx, 0xE8ECF8, 255, shown, maxw);
    }
}
