// Badge.hpp - ported from Badge.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class Badge : public View {
public:
    Badge() { setBackgroundColor(0xFFFF3B30); } // Paint.rgb(220,50,50)
    void setText(const std::string& t) { text_ = t; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setTextSize(float s) { textSize_ = s; }
    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(13)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t r = (width() < height() ? width() : height()) / 2;
        int32_t cx = absX + width()/2, cy = absY + height()/2;
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillCircle(cx, cy, r, br, bg, bb, ba);
        textCenter(canvas, text_, absX, absY, width(), height(), ts(), {txR_, txG_, txB_});
    }
private:
    std::string text_;
    uint8_t txR_=255, txG_=255, txB_=255;
    float textSize_ = 0.0f;  // 0: tamanho do tema
};
}
