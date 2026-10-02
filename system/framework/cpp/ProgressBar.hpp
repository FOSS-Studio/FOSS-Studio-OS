// ProgressBar.hpp - ported from ProgressBar.java. "indeterminate" mode
// draws a fixed-position bar (matches the original's own comment: "barra
// animada (posição fixa no render estático)" - the original never
// animated it either, it's a static placeholder in both versions).
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ProgressBar : public View {
public:
    ProgressBar() = default;
    void setProgress(int32_t p) { progress_ = p < 0 ? 0 : (p > max_ ? max_ : p); }
    int32_t getProgress() const { return progress_; }
    void setMax(int32_t m) { max_ = m; }
    void setIndeterminate(bool i) { indeterminate_ = i; }
    void setFillColor(uint8_t r,uint8_t g,uint8_t b) { fR_=r;fG_=g;fB_=b; }
    void setTrackColor(uint8_t r,uint8_t g,uint8_t b) { tR_=r;tG_=g;tB_=b; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t h = height();
        canvas.fillRoundRect(absX, absY, width(), h, h/2, tR_, tG_, tB_, 255);
        if (indeterminate_) {
            int32_t bw = width() / 3;
            canvas.fillRoundRect(absX + width()/4, absY, bw, h, h/2, fR_, fG_, fB_, 255);
        } else {
            float pct = max_ > 0 ? (float)progress_ / (float)max_ : 0.0f;
            int32_t fw = h > (int32_t)(width()*pct) ? h : (int32_t)(width()*pct);
            canvas.fillRoundRect(absX, absY, fw, h, h/2, fR_, fG_, fB_, 255);
            std::string pctText = std::to_string(progress_) + "%";
            canvas.drawText(pctText, absX + fw/2 - 8, absY + (int32_t)(h/2.0f + h*0.25f), h*0.65f, 255,255,255);
        }
    }
private:
    int32_t progress_ = 0, max_ = 100;
    bool indeterminate_ = false;
    uint8_t fR_=80, fG_=140, fB_=255;
    uint8_t tR_=50, tG_=50, tB_=60;
};
}
