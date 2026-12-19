// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#define STB_TRUETYPE_IMPLEMENTATION
#include "../render/stb_truetype.h"
#pragma GCC diagnostic pop

struct Font::Impl {
    stbtt_fontinfo info;
    uint8_t* data = nullptr;
    int ascent = 0, descent = 0, gap = 0;
};

namespace {
constexpr size_t kFontMax = 4u << 20;
constexpr int kMinPx = 4, kMaxPx = 200;
}  // namespace

int utf8_next(const char* s, size_t* i) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(s) + *i;
    const uint8_t c = p[0];
    if (c == 0) return 0;
    if (c < 0x80) {
        (*i)++;
        return c;
    }
    int len = 0, cp = 0, min = 0;
    if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; min = 0x80; }
    else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; min = 0x800; }
    else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; min = 0x10000; }
    else { (*i)++; return '?'; }
    for (int k = 1; k < len; k++) {
        if ((p[k] & 0xC0) != 0x80) { (*i)++; return '?'; }  // inclui o fim da string (0)
        cp = (cp << 6) | (p[k] & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) { (*i)++; return '?'; }
    *i += size_t(len);
    return cp;
}

Font::Font() : impl_(new Impl), loaded_(false) { memset(cache_, 0, sizeof cache_); }
Font::~Font() {
    clear_cache();
    free(impl_->data);
    delete impl_;
}

void Font::clear_cache() {
    for (Glyph& g : cache_) {
        if (g.used) stbtt_FreeBitmap(g.bmp, nullptr);
        g = Glyph();
    }
}

bool Font::load_mem(const uint8_t* data, size_t n) {
    if (!data || n < 12 || n > kFontMax) return false;
    uint8_t* copy = static_cast<uint8_t*>(malloc(n));
    if (!copy) return false;
    memcpy(copy, data, n);
    const int off = stbtt_GetFontOffsetForIndex(copy, 0);
    stbtt_fontinfo info;
    if (off < 0 || !stbtt_InitFont(&info, copy, off)) {
        free(copy);
        return false;
    }
    clear_cache();
    free(impl_->data);
    impl_->data = copy;
    impl_->info = info;
    stbtt_GetFontVMetrics(&impl_->info, &impl_->ascent, &impl_->descent, &impl_->gap);
    loaded_ = impl_->ascent - impl_->descent > 0;
    return loaded_;
}

bool Font::load(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    uint8_t* buf = static_cast<uint8_t*>(malloc(kFontMax + 1));
    if (!buf) {
        fclose(f);
        return false;
    }
    const size_t n = fread(buf, 1, kFontMax + 1, f);
    fclose(f);
    const bool ok = n <= kFontMax && load_mem(buf, n);
    free(buf);
    return ok;
}

const Font::Glyph* Font::glyph(int cp, int px) {
    Glyph& g = cache_[(unsigned(cp) * 2654435761u + unsigned(px) * 40503u) % unsigned(kCache)];
    if (g.used && g.cp == cp && g.px == px) return &g;
    if (g.used) stbtt_FreeBitmap(g.bmp, nullptr);
    g = Glyph();
    const float scale = stbtt_ScaleForPixelHeight(&impl_->info, float(px));
    int gi = stbtt_FindGlyphIndex(&impl_->info, cp);
    if (gi == 0 && cp != '?') gi = stbtt_FindGlyphIndex(&impl_->info, '?');  // a fonte nao tem: desenha '?'
    int adv = 0, lsb = 0;
    stbtt_GetGlyphHMetrics(&impl_->info, gi, &adv, &lsb);
    g.cp = cp;  // a chave e o que foi pedido
    g.px = px;
    g.adv = int(float(adv) * scale + 0.5f);
    g.bmp = stbtt_GetGlyphBitmap(&impl_->info, scale, scale, gi, &g.w, &g.h, &g.xoff, &g.yoff);
    if (!g.bmp) g.w = g.h = 0;
    g.used = true;
    return &g;
}

int Font::line_height(int px) {
    if (!loaded_) return px;
    px = px < kMinPx ? kMinPx : px > kMaxPx ? kMaxPx : px;
    const float scale = stbtt_ScaleForPixelHeight(&impl_->info, float(px));
    return int(float(impl_->ascent - impl_->descent + impl_->gap) * scale + 0.5f);
}

int Font::measure(const char* utf8, int px) {
    if (!loaded_ || !utf8) return 0;
    px = px < kMinPx ? kMinPx : px > kMaxPx ? kMaxPx : px;
    int w = 0;
    size_t i = 0;
    while (int cp = utf8_next(utf8, &i)) {
        if (cp < 0x20 || cp == 0x7f) continue;
        w += glyph(cp, px)->adv;
        if (w > (1 << 24)) break;
    }
    return w;
}

// Quantos bytes do texto cabem em max_w; se nao cabe tudo, deixa espaco para as reticencias.
int Font::fit(const char* utf8, int px, int max_w, size_t* cut_bytes, bool* cut) {
    const int dots = glyph('.', px)->adv * 3;
    int w = 0, w_at_cut = 0;
    size_t i = 0, cut_at = 0;
    *cut = false;
    for (;;) {
        const int cp = utf8_next(utf8, &i);
        if (cp == 0) break;
        if (cp < 0x20 || cp == 0x7f) continue;
        const int a = glyph(cp, px)->adv;
        if (w + a + dots <= max_w) { cut_at = i; w_at_cut = w + a; }  // ate aqui cabe, com as reticencias
        w += a;
        if (w > max_w) {
            *cut = true;
            *cut_bytes = cut_at;
            return w_at_cut;
        }
    }
    *cut_bytes = i;
    return w;
}

int Font::draw(const Surface& s, int x, int y, int px, uint32_t rgb, uint32_t alpha, const char* utf8, int max_w) {
    if (!loaded_ || !utf8 || !s.px || max_w <= 0 || alpha == 0) return 0;
    if (alpha > 255) alpha = 255;
    px = px < kMinPx ? kMinPx : px > kMaxPx ? kMaxPx : px;
    size_t stop = 0;
    bool cut = false;
    fit(utf8, px, max_w, &stop, &cut);
    if (cut && glyph('.', px)->adv * 3 > max_w) return 0;  // nem as reticencias cabem
    const float scale = stbtt_ScaleForPixelHeight(&impl_->info, float(px));
    const int base = y + int(float(impl_->ascent) * scale + 0.5f);
    const uint32_t cr = (rgb >> 16) & 255, cg = (rgb >> 8) & 255, cb = rgb & 255;
    int pen = x;
    size_t i = 0;
    auto put = [&](int cp) {
        const Glyph* g = glyph(cp, px);
        for (int gy = 0; gy < g->h; gy++) {
            const int py = base + g->yoff + gy;
            if (py < 0 || py >= int(s.h)) continue;
            uint8_t* row = s.px + size_t(py) * s.stride;
            for (int gx = 0; gx < g->w; gx++) {
                const int pxx = pen + g->xoff + gx;
                if (pxx < 0 || pxx >= int(s.w)) continue;
                const uint32_t a = (uint32_t(g->bmp[gy * g->w + gx]) * alpha + 127) / 255;
                if (a == 0) continue;
                uint8_t* d = row + size_t(pxx) * 4;
                const uint32_t ia = 255 - a;
                d[0] = uint8_t((cb * a + d[0] * ia + 127) / 255);
                d[1] = uint8_t((cg * a + d[1] * ia + 127) / 255);
                d[2] = uint8_t((cr * a + d[2] * ia + 127) / 255);
                d[3] = uint8_t(a + (d[3] * ia + 127) / 255);
            }
        }
        pen += g->adv;
    };
    while (i < stop) {
        const int cp = utf8_next(utf8, &i);
        if (cp == 0) break;
        if (cp < 0x20 || cp == 0x7f) continue;
        put(cp);
    }
    if (cut) for (int k = 0; k < 3; k++) put('.');
    return pen - x;
}
