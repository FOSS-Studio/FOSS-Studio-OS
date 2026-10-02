// CircleView.hpp - ported from CircleView.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class CircleView : public View {
public:
    CircleView() { setBackgroundColor(0xFF5064C8); } // Paint.rgb(80,100,200)
    void setText(const std::string& t) { text_ = t; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setTextSize(float s) { textSize_ = s; }
    void setBorderColor(uint8_t r,uint8_t g,uint8_t b) { bR_=r;bG_=g;bB_=b; }
    void setBorderWidth(int32_t w) { borderWidth_ = w; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t cx = absX + width()/2, cy = absY + height()/2;
        int32_t r = (width() < height() ? width() : height()) / 2;
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillCircle(cx, cy, r, br, bg, bb, ba);
        if (borderWidth_ > 0) canvas.strokeCircle(cx, cy, r, borderWidth_, bR_, bG_, bB_, 255);
        if (!text_.empty()) {
            int32_t tx = cx - static_cast<int32_t>(text_.size() * textSize_ * 0.28f);
            int32_t ty = cy + static_cast<int32_t>(textSize_ / 3.0f);
            canvas.drawText(text_, tx, ty, textSize_, txR_, txG_, txB_);
        }
    }
private:
    std::string text_;
    uint8_t txR_=255, txG_=255, txB_=255;
    float textSize_ = 16.0f;
    uint8_t bR_=0, bG_=0, bB_=0;
    int32_t borderWidth_ = 0;
};
}
