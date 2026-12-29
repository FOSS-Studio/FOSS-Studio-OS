// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "bar.h"

#include "../dds/msg.h"

namespace {
void fill(const Surface& s, int32_t x0, int32_t x1, uint32_t argb) {
    for (uint32_t j = 0; j < s.h; j++) {
        uint32_t* row = reinterpret_cast<uint32_t*>(s.px + size_t(j) * s.stride);
        for (int32_t i = x0; i < x1 && i < int32_t(s.w); i++) row[i] = argb;
    }
}
}  // namespace

void Bar::resize(uint32_t w, uint32_t h) {
    w_ = w;
    h_ = h;
    for (NavButton& d : down_) d = NavButton::None;
}

NavButton Bar::at(int32_t x, int32_t y) const {
    if (x < 0 || y < 0 || x >= int32_t(w_) || y >= int32_t(h_)) return NavButton::None;
    return x < int32_t(w_ / 2) ? NavButton::Back : NavButton::Home;
}

NavButton Bar::touch(uint32_t finger, uint32_t phase, int32_t x, int32_t y, bool* redraw) {
    *redraw = false;
    if (finger >= kFingers) return NavButton::None;
    NavButton& d = down_[finger];
    if (phase == kTouchDown) {
        d = at(x, y);
        *redraw = d != NavButton::None;
        return NavButton::None;
    }
    if (phase == kTouchMove || d == NavButton::None) return NavButton::None;
    const NavButton b = d;
    d = NavButton::None;
    *redraw = true;
    return phase == kTouchUp && at(x, y) == b ? b : NavButton::None;
}

void Bar::draw(const Surface& s, Font& font) const {
    const int32_t half = int32_t(w_ / 2);
    bool back = false, home = false;
    for (NavButton d : down_) {
        back = back || d == NavButton::Back;
        home = home || d == NavButton::Home;
    }
    fill(s, 0, half, back ? 0xFFEAF0FDu : 0xFFE5E7ECu);
    fill(s, half, int32_t(s.w), home ? 0xFFEAF0FDu : 0xFFE5E7ECu);
    if (!font.loaded()) return;
    int px = int(h_ * 2 / 5);
    px = px < 4 ? 4 : px > 200 ? 200 : px;
    const int y = (int(h_) - font.line_height(px)) / 2;
    const char* const label[2] = {"\xE2\x80\xB9 Voltar", "In\xC3\xAD" "cio"};
    for (int i = 0; i < 2; i++) font.draw(s, i * half + (half - font.measure(label[i], px)) / 2, y, px, 0x14161A, 255, label[i], half);
}
