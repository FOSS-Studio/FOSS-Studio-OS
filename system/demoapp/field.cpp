// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "field.h"

#include "../dds/msg.h"

namespace {
void fill(const Surface& s, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t argb) {
    for (int32_t j = y < 0 ? 0 : y; j < y + h && j < int32_t(s.h); j++) {
        uint32_t* row = reinterpret_cast<uint32_t*>(s.px + size_t(j) * s.stride);
        for (int32_t i = x < 0 ? 0 : x; i < x + w && i < int32_t(s.w); i++) row[i] = argb;
    }
}
}  // namespace

bool field_hit(uint32_t w, uint32_t h, int32_t x, int32_t y) {
    return x >= int32_t(w / 12) && x < int32_t(w - w / 12) && y >= int32_t(h / 10) && y < int32_t(h / 10 + h / 14);
}

void field_type(Field* f, uint32_t cp) {
    if (cp == kTextEnter) {
        f->focused = false;
        return;
    }
    if (cp == kTextBackspace) {  // tira um caractere inteiro, nao so um byte
        while (f->len > 0 && (uint8_t(f->text[f->len - 1]) & 0xC0) == 0x80) f->len--;
        if (f->len > 0) f->len--;
        f->text[f->len] = 0;
        return;
    }
    char u[4];
    size_t n = 0;
    if (cp < 0x80) {
        u[n++] = char(cp);
    } else if (cp < 0x800) {
        u[n++] = char(0xC0 | (cp >> 6));
        u[n++] = char(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        u[n++] = char(0xE0 | (cp >> 12));
        u[n++] = char(0x80 | ((cp >> 6) & 0x3F));
        u[n++] = char(0x80 | (cp & 0x3F));
    } else {
        u[n++] = char(0xF0 | (cp >> 18));
        u[n++] = char(0x80 | ((cp >> 12) & 0x3F));
        u[n++] = char(0x80 | ((cp >> 6) & 0x3F));
        u[n++] = char(0x80 | (cp & 0x3F));
    }
    if (f->len + n >= sizeof f->text) return;  // cheio
    for (size_t i = 0; i < n; i++) f->text[f->len++] = u[i];
    f->text[f->len] = 0;
}

void field_draw(const Surface& s, Font& font, const Field& f) {
    const int32_t x = int32_t(s.w / 12), y = int32_t(s.h / 10), w = int32_t(s.w) - 2 * x, h = int32_t(s.h / 14);
    fill(s, x, y, w, h, f.focused ? 0xFF2557D6u : 0xFFE5E7ECu);
    fill(s, x + 3, y + 3, w - 6, h - 6, 0xFFFFFFFFu);
    const int px = h / 2 < 4 ? 4 : h / 2 > 200 ? 200 : h / 2;
    const bool empty = f.len == 0;
    font.draw(s, x + 12, y + (h - font.line_height(px)) / 2, px, empty ? 0x575D68u : 0x14161Au, 255, empty ? "Toque para escrever" : f.text, w - 24);
}
