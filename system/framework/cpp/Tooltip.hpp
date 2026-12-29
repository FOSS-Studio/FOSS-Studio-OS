// Tooltip.hpp - ported from Tooltip.java. arrowDir stored but the
// original never actually draws an arrow shape either (field exists,
// unused in drawRelative) - ported faithfully as-is.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class Tooltip : public View {
public:
    Tooltip() { setBackgroundColor(0xFF1E1E2D); } // Paint.rgb(30,30,45)
    void setText(const std::string& t) { text_ = t; }
    void setArrowDir(int32_t d) { arrowDir_ = d; }
    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(13)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 6, br,bg,bb,ba);
        textCenter(canvas, text_, absX, absY, width(), height(), ts(), {txR_,txG_,txB_});
    }
private:
    std::string text_;
    uint8_t txR_=255,txG_=255,txB_=255;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    int32_t arrowDir_ = 0;
};
}
