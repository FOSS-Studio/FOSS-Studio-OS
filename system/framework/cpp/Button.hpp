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
#include "Theme.hpp"
#include "Canvas.hpp"

namespace rootos {

class Button : public View {
public:
    // Botao cheio azul (iOS). Sem cor de texto do app, ela sai preta ou branca conforme o fundo.
    Button() { setBackgroundColor(0xFF007AFF); }
    bool showsPress() const override { return true; }

    void setText(const std::string& text) { text_ = text; }
    const std::string& text() const { return text_; }

    void setTextColor(uint8_t r, uint8_t g, uint8_t b) {
        txR_ = r; txG_ = g; txB_ = b;
        ownText_ = true;
    }

    // absX/absY are this button's absolute position on the canvas -
    // already resolved by View::drawTreeAt() from the parent chain.
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        theme::Color text{txR_, txG_, txB_};
        if (!ownText_) text = (br*3 + bg*6 + bb) / 10 > 170 ? theme::kBlue : theme::kWhite;
        if (pressedY_ >= 0) { br = br*4/5; bg = bg*4/5; bb = bb*4/5; }
        canvas.fillRoundRect(absX, absY, width(), height(), pt(12), br,bg,bb,ba);
        if (!text_.empty()) textCenter(canvas, text_, absX, absY, width(), height(), float(pt(theme::kBody)), text);
    }

private:
    std::string text_;
    uint8_t txR_ = 0, txG_ = 0, txB_ = 0;
    bool ownText_ = false;
};

} // namespace rootos

