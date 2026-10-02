// Button.hpp
//
// First real component built on rootos::View. Exists mainly to prove
// the View -> Canvas -> render.c chain actually paints pixels, not
// just compiles - see test_integration.cpp for the proof.
//
// Background color comes from the base View class (setBackgroundColor/
// getBackgroundColor, packed ARGB) - Button used to have its own
// separate bgR_/bgG_/bgB_/bgA_ fields, but that duplicated something
// every component needs, so it moved to View once the original
// View.java turned up and confirmed background color is a base-class
// concept, not a Button-specific one. Button::draw() calls
// View::draw() first (paints the background) then adds its own text
// on top - this is the pattern every future component should follow.
//
// Deliberately minimal otherwise: no press/hover states, no padding/
// alignment logic, no font metrics (drawText's vertical centering is
// a rough approximation - real centering needs glyph metrics from
// canvas_load_font, which is not wired up yet - see Canvas.hpp's own
// "NOT YET TESTED" note on fonts).

#pragma once

#include <cstdint>
#include <string>

#include "View.hpp"
#include "Canvas.hpp"

namespace rootos {

class Button : public View {
public:
    Button() {
        // Default light-gray background, opaque - matches the old
        // hardcoded default (200,200,200,255) from before this class
        // used the inherited background color.
        setBackgroundColor(0xFFC8C8C8);
    }

    void setText(const std::string& text) { text_ = text; }
    const std::string& text() const { return text_; }

    void setTextColor(uint8_t r, uint8_t g, uint8_t b) {
        txR_ = r; txG_ = g; txB_ = b;
    }

    // absX/absY are this button's absolute position on the canvas -
    // already resolved by View::drawTreeAt() from the parent chain.
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY); // paints background, if set
        if (!text_.empty()) {
            // Rough vertical centering guess (half the button height).
            // Real centering needs font ascent/descent metrics.
            canvas.drawText(text_, absX + 8, absY + height() / 2, 16.0f,
                             txR_, txG_, txB_);
        }
    }

private:
    std::string text_;
    uint8_t txR_ = 0, txG_ = 0, txB_ = 0;
};

} // namespace rootos

