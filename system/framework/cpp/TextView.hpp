// TextView.hpp
//
// Ported from framework/src/TextView.java. Displays a text label.
//
// draw() calls View::draw() first (paints background if set), then
// draws the text - matches the original's
// drawRelative() -> super.drawRelative() -> drawText() sequence.
//
// NOT PORTED: `gravity` (left/center/right alignment) - the original
// TextView.java stores this field but its own drawRelative() never
// actually reads it either (text is always drawn flush-left at x).
// Ported faithfully: the field exists and is settable, but has no
// effect on layout yet, same as the source.
//
// NOT PORTED: `bold` - render.c has no bold-font-variant rasterization
// (single font loaded via canvas_load_font, no weight selection).
// Stored but currently has no visual effect - would need render.c to
// support loading/selecting a second bold font face to matter.

#pragma once

#include <cstdint>
#include <string>

#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"

namespace rootos {

class TextView : public View {
public:
    TextView() = default;

    void setText(const std::string& t) { text_ = t; }
    const std::string& getText() const { return text_; }

    void setTextColor(uint8_t r, uint8_t g, uint8_t b) { txR_ = r; txG_ = g; txB_ = b; }
    void setTextSize(float s) { textSize_ = s; }
    void setBold(bool b) { bold_ = b; }       // see note above - not wired to rendering yet
    void setGravity(const std::string& g) { gravity_ = g; } // see note above - not wired yet
    bool isBold() const { return bold_; }
    const std::string& getGravity() const { return gravity_; }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY); // background, if set
        if (!text_.empty()) {
            // Matches original: ty = y - wy + textSize (baseline offset
            // by the text size itself). absY already IS the "y - wy"
            // part (drawTreeAt already subtracted/accumulated parent
            // offsets), so we just add ts() here.
                        textAt(canvas, text_, absX, absY, height(), ts(), {txR_, txG_, txB_});
        }
    }

private:
    std::string text_;
    uint8_t txR_ = 0, txG_ = 0, txB_ = 0; // default white, matches Paint.rgb(255,255,255)
    float textSize_ = 0.0f;  // 0: tamanho do tema
    bool bold_ = false;
    std::string gravity_ = "left";
};

} // namespace rootos
