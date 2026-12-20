// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "demoapp.h"

#include <string.h>

namespace {

constexpr uint32_t kWhite = 0xFFFFFFFFu;

// bits: a=1 b=2 c=4 d=8 e=16 f=32 g=64
constexpr uint8_t kSeg[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

void fill(uint8_t* px, uint32_t stride, uint32_t w, uint32_t h, int32_t x, int32_t y, int32_t rw, int32_t rh, uint32_t c) {
    for (int32_t j = y < 0 ? 0 : y; j < y + rh && j < int32_t(h); j++) {
        uint32_t* row = reinterpret_cast<uint32_t*>(px + size_t(j) * stride);
        for (int32_t i = x < 0 ? 0 : x; i < x + rw && i < int32_t(w); i++) row[i] = c;
    }
}

void digit(uint8_t* px, uint32_t stride, uint32_t w, uint32_t h, int32_t x, int32_t y, int32_t dw, int32_t dh, int d) {
    const int32_t t = dw / 5 < 1 ? 1 : dw / 5, hh = dh / 2;
    const uint8_t m = kSeg[d];
    if (m & 1) fill(px, stride, w, h, x + t, y, dw - 2 * t, t, kWhite);
    if (m & 2) fill(px, stride, w, h, x + dw - t, y + t, t, hh - t, kWhite);
    if (m & 4) fill(px, stride, w, h, x + dw - t, y + hh, t, hh - t, kWhite);
    if (m & 8) fill(px, stride, w, h, x + t, y + dh - t, dw - 2 * t, t, kWhite);
    if (m & 16) fill(px, stride, w, h, x, y + hh, t, hh - t, kWhite);
    if (m & 32) fill(px, stride, w, h, x, y + t, t, hh - t, kWhite);
    if (m & 64) fill(px, stride, w, h, x + t, y + hh - t / 2, dw - 2 * t, t, kWhite);
}

}  // namespace

uint32_t demo_bg(uint32_t uid) {
    const uint32_t h = uid * 2654435761u;
    return 0xFF000000u | ((64u + ((h >> 16) & 0x7Fu)) << 16) | ((64u + ((h >> 8) & 0x7Fu)) << 8) | (64u + (h & 0x7Fu));
}

void demo_draw(uint8_t* px, uint32_t stride, uint32_t w, uint32_t h, uint32_t uid) {
    fill(px, stride, w, h, 0, 0, int32_t(w), int32_t(h), demo_bg(uid));
    char s[16];
    int n = 0;
    for (uint32_t v = uid; n < 10; v /= 10) {  // digitos de tras para frente
        s[n++] = char('0' + v % 10);
        if (v < 10) break;
    }
    int32_t dw = int32_t(w) / (n + 3);
    if (dw > int32_t(h) / 4) dw = int32_t(h) / 4;
    if (dw < 5) return;  // tela pequena demais para os digitos: so a cor
    const int32_t dh = dw * 2, gap = dw / 3;
    const int32_t total = n * dw + (n - 1) * gap;
    int32_t x = (int32_t(w) - total) / 2;
    const int32_t y = (int32_t(h) - dh) / 2;
    for (int i = n - 1; i >= 0; i--) {
        digit(px, stride, w, h, x, y, dw, dh, s[i] - '0');
        x += dw + gap;
    }
}
