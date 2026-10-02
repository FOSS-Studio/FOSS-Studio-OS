// Tooltip.hpp - ported from Tooltip.java. arrowDir stored but the
// original never actually draws an arrow shape either (field exists,
// unused in drawRelative) - ported faithfully as-is.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class Tooltip : public View {
public:
    Tooltip() { setBackgroundColor(0xFF1E1E2D); } // Paint.rgb(30,30,45)
    void setText(const std::string& t) { text_ = t; }
    void setArrowDir(int32_t d) { arrowDir_ = d; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 6, br,bg,bb,ba);
        canvas.drawText(text_, absX+10, absY+(int32_t)(height()/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
    }
private:
    std::string text_;
    uint8_t txR_=255,txG_=255,txB_=255;
    float textSize_ = 13.0f;
    int32_t arrowDir_ = 0;
};
}
