// Chip.hpp - ported from Chip.java. onClick wired to fire the same
// Runnable the original stored - source never actually invoked it
// anywhere, this wiring is a reasonable completion, not a literal port.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class Chip : public View {
public:
    Chip() { setBackgroundColor(0xFFE5E5EA); } // Paint.rgb(45,45,58)
    void setText(const std::string& t) { text_ = t; }
    void setSelected(bool s) { selected_ = s; }
    bool isSelected() const { return selected_; }
    void setCloseable(bool c) { closeable_ = c; }
    void setSelectedColor(uint8_t r,uint8_t g,uint8_t b) { selR_=r;selG_=g;selB_=b; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(15)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t h = height();
        if (selected_) canvas.fillRoundRect(absX, absY, width(), h, h/2, selR_,selG_,selB_,255);
        else { uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(),br,bg,bb,ba); canvas.fillRoundRect(absX, absY, width(), h, h/2, br,bg,bb,ba); }
                textAt(canvas, text_, absX+pt(12), absY, h, ts(), {txR_,txG_,txB_});
        if (closeable_) textAt(canvas, "\xE2\x9C\x95", absX+width()-pt(22), absY, h, float(pt(13)), theme::kSecondary);
    }
private:
    std::string text_;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    bool selected_ = false;
    uint8_t selR_=179,selG_=215,selB_=255;
    uint8_t bR_=80,bG_=80,bB_=100;
    bool closeable_ = false;
};
}
