// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "keyboard.h"

#include "../dds/msg.h"

#include <string.h>

namespace {
// Cores do desenho claro aprovado para o app (CTX/SPECS/app-emulador-telas.md); provisorio aqui.
constexpr uint32_t kBg = 0xE5E7EC, kKeyBg = 0xFFFFFF, kSpecialBg = 0xF5F6F8, kPressed = 0xEAF0FD, kInk = 0x14161A, kAccent = 0x2557D6;

void fill(const Surface& s, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t rgb) {
    const int32_t x1 = x + w > int32_t(s.w) ? int32_t(s.w) : x + w, y1 = y + h > int32_t(s.h) ? int32_t(s.h) : y + h;
    for (int32_t j = y < 0 ? 0 : y; j < y1; j++) {
        uint32_t* line = reinterpret_cast<uint32_t*>(s.px + size_t(j) * s.stride);
        for (int32_t i = x < 0 ? 0 : x; i < x1; i++) line[i] = 0xFF000000u | rgb;
    }
}

uint32_t upper(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    return cp == 0xE7 ? 0xC7 : cp;  // c cedilha
}

void utf8_of(uint32_t cp, char out[5]) {  // so o que o teclado tem (ate 3 bytes)
    int n = 0;
    if (cp < 0x80) {
        out[n++] = char(cp);
    } else if (cp < 0x800) {
        out[n++] = char(0xC0 | (cp >> 6));
        out[n++] = char(0x80 | (cp & 0x3F));
    } else {
        out[n++] = char(0xE0 | (cp >> 12));
        out[n++] = char(0x80 | ((cp >> 6) & 0x3F));
        out[n++] = char(0x80 | (cp & 0x3F));
    }
    out[n] = 0;
}
}  // namespace

uint32_t keyboard_height_for(uint32_t screen_w, uint32_t screen_h) {
    const uint32_t wanted = screen_w * 3 / 5, most = screen_h * 2 / 5;
    const uint32_t h = wanted < most ? wanted : most;
    return h ? h : 1;
}

Keyboard::Keyboard() : w_(0), h_(0), n_(0), shift_(false), symbols_(false), keys_{}, down_{} { reset(); }

void Keyboard::resize(uint32_t w, uint32_t h) {
    w_ = w;
    h_ = h;
    reset();
}

void Keyboard::reset() {
    shift_ = symbols_ = false;
    for (int& d : down_) d = -1;
    layout();
}

void Keyboard::add(KeyKind k, uint32_t cp, int32_t x, int32_t y, int32_t w) {
    if (n_ < kMaxKeys) keys_[n_++] = Key{k, cp, x, y, w, int32_t(h_ / 4)};
}

void Keyboard::row(const char* chars, int r, int32_t left, int32_t cell) {
    size_t i = 0;
    int32_t x = left;
    for (int cp = utf8_next(chars, &i); cp; cp = utf8_next(chars, &i), x += cell) add(KeyKind::Char, uint32_t(cp), x, r * int32_t(h_ / 4), cell);
}

void Keyboard::layout() {
    n_ = 0;
    if (!w_ || !h_) return;
    const int32_t u = int32_t(w_ / 10), rh = int32_t(h_ / 4), W = int32_t(w_);
    row(symbols_ ? "1234567890" : "qwertyuiop", 0, 0, u);
    row(symbols_ ? "@#$%&-+()=" : "asdfghjkl\xC3\xA7", 1, 0, u);
    const char* third = symbols_ ? "*\"':;!?" : "zxcvbnm";
    const int32_t side = (W - 7 * u) / 2;
    if (symbols_) add(KeyKind::Char, '_', 0, 2 * rh, side);
    else add(KeyKind::Shift, 0, 0, 2 * rh, side);
    row(third, 2, side, u);
    add(KeyKind::Backspace, 0, side + 7 * u, 2 * rh, W - side - 7 * u);
    const int32_t y = 3 * rh;
    add(KeyKind::Page, 0, 0, y, 2 * u);
    add(KeyKind::Char, ',', 2 * u, y, u);
    add(KeyKind::Space, ' ', 3 * u, y, 4 * u);
    add(KeyKind::Char, '.', 7 * u, y, u);
    add(KeyKind::Enter, 0, 8 * u, y, W - 8 * u);
}

int Keyboard::at(int32_t x, int32_t y) const {
    for (uint32_t i = 0; i < n_; i++) {
        const Key& k = keys_[i];
        if (x >= k.x && x < k.x + k.w && y >= k.y && y < k.y + k.h) return int(i);
    }
    return -1;
}

uint32_t Keyboard::touch(uint32_t finger, uint32_t phase, int32_t x, int32_t y, bool* redraw) {
    *redraw = false;
    if (finger >= kFingers) return 0;
    int& d = down_[finger];
    if (phase == kTouchDown) {
        d = at(x, y);
        *redraw = d >= 0;
        return 0;
    }
    if (phase == kTouchMove || d < 0) return 0;
    const int k = d;
    d = -1;
    *redraw = true;
    if (phase != kTouchUp || at(x, y) != k) return 0;
    const Key& key = keys_[k];
    switch (key.kind) {
    case KeyKind::Shift: shift_ = !shift_; return 0;
    case KeyKind::Page:
        symbols_ = !symbols_;
        shift_ = false;
        for (int& other : down_) other = -1;  // as teclas mudam de lugar
        layout();
        return 0;
    case KeyKind::Backspace: return kTextBackspace;
    case KeyKind::Enter: return kTextEnter;
    case KeyKind::Space: return ' ';
    case KeyKind::Char: break;
    }
    const uint32_t cp = shift_ ? upper(key.cp) : key.cp;
    shift_ = false;  // shift vale para uma letra
    return cp;
}

void Keyboard::draw(const Surface& s, Font& font) const {
    fill(s, 0, 0, int32_t(s.w), int32_t(s.h), kBg);
    const int32_t gap = int32_t(w_ / 160) + 1;
    int px = int(h_ / 4) * 2 / 5;
    px = px < 4 ? 4 : px > 200 ? 200 : px;
    for (uint32_t i = 0; i < n_; i++) {
        const Key& k = keys_[i];
        bool pressed = false;
        for (int d : down_) pressed = pressed || d == int(i);
        const bool special = k.kind != KeyKind::Char && k.kind != KeyKind::Space;
        fill(s, k.x + gap, k.y + gap, k.w - 2 * gap, k.h - 2 * gap, pressed ? kPressed : special ? kSpecialBg : kKeyBg);
        char label[8] = "";
        switch (k.kind) {
        case KeyKind::Char: utf8_of(shift_ ? upper(k.cp) : k.cp, label); break;
        case KeyKind::Shift: utf8_of(0x21E7, label); break;
        case KeyKind::Backspace: utf8_of(0x232B, label); break;
        case KeyKind::Enter: utf8_of(0x21B5, label); break;
        case KeyKind::Page: strcpy(label, symbols_ ? "ABC" : "123"); break;
        case KeyKind::Space: break;
        }
        if (!label[0] || !font.loaded()) continue;
        const int tw = font.measure(label, px);
        font.draw(s, k.x + (k.w - tw) / 2, k.y + (k.h - font.line_height(px)) / 2, px, k.kind == KeyKind::Shift && shift_ ? kAccent : kInk, 255, label, k.w);
    }
}
