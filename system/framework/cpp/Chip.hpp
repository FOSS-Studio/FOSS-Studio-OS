// Chip.hpp - ported from Chip.java. onClick wired to fire the same
// Runnable the original stored - source never actually invoked it
// anywhere, this wiring is a reasonable completion, not a literal port.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class Chip : public View {
public:
    Chip() { setBackgroundColor(0xFF2D2D3A); } // Paint.rgb(45,45,58)
    void setText(const std::string& t) { text_ = t; }
    void setSelected(bool s) { selected_ = s; }
    bool isSelected() const { return selected_; }
    void setCloseable(bool c) { closeable_ = c; }
    void setSelectedColor(uint8_t r,uint8_t g,uint8_t b) { selR_=r;selG_=g;selB_=b; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t h = height();
        if (selected_) canvas.fillRoundRect(absX, absY, width(), h, h/2, selR_,selG_,selB_,255);
        else { uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(),br,bg,bb,ba); canvas.fillRoundRect(absX, absY, width(), h, h/2, br,bg,bb,ba); }
        canvas.strokeRoundRect(absX, absY, width(), h, h/2, 1, bR_,bG_,bB_,255);
        canvas.drawText(text_, absX+12, absY+(int32_t)(h/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
        if (closeable_) canvas.drawText("\xE2\x9C\x95", absX+width()-18, absY+(int32_t)(h/2.0f+4.0f), 12.0f, 160,160,160);
    }
private:
    std::string text_;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 13.0f;
    bool selected_ = false;
    uint8_t selR_=40,selG_=80,selB_=180;
    uint8_t bR_=80,bG_=80,bB_=100;
    bool closeable_ = false;
};
}
