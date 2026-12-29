// Divider.hpp
//
// Ported from framework/src/Divider.java. A thin colored line, either
// horizontal or vertical.
//
// NOTE: draw() deliberately does NOT call View::draw() first - this
// matches the original Divider.drawRelative(), which skips the base
// background painting entirely and only draws its own color rect.
// (Contrast with TextView, which DOES call the base draw first - not
// every component follows the same pattern, this is intentional
// per-component behavior copied faithfully from the source.)

#pragma once

#include <cstdint>

#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"

namespace rootos {

class Divider : public View {
public:
    Divider() = default;

    void setColor(uint8_t r, uint8_t g, uint8_t b) { r_ = r; g_ = g; b_ = b; }
    void setVertical(bool v) { vertical_ = v; }
    bool isVertical() const { return vertical_; }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        canvas.fillRect(absX, absY, width(), height(), r_, g_, b_, 255);
    }

private:
    uint8_t r_ = 198, g_ = 198, b_ = 200; // default dark gray, matches Paint.rgb(60,60,70)
    bool vertical_ = false;
};

} // namespace rootos
