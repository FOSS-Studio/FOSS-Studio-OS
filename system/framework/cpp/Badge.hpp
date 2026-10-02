// Badge.hpp - ported from Badge.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class Badge : public View {
public:
    Badge() { setBackgroundColor(0xFFDC3232); } // Paint.rgb(220,50,50)
    void setText(const std::string& t) { text_ = t; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setTextSize(float s) { textSize_ = s; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t r = (width() < height() ? width() : height()) / 2;
        int32_t cx = absX + width()/2, cy = absY + height()/2;
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillCircle(cx, cy, r, br, bg, bb, ba);
        int32_t tx = cx - static_cast<int32_t>(text_.size() * textSize_ * 0.28f);
        int32_t ty = cy + static_cast<int32_t>(textSize_ / 3.0f);
        canvas.drawText(text_, tx, ty, textSize_, txR_, txG_, txB_);
    }
private:
    std::string text_;
    uint8_t txR_=255, txG_=255, txB_=255;
    float textSize_ = 12.0f;
};
}
