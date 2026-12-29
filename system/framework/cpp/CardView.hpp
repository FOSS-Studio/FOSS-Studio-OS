// CardView.hpp - ported from CardView.java.
#pragma once
#include <cstdint>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class CardView : public View {
public:
    CardView() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(38,38,48)
    void setBorderColor(uint8_t r,uint8_t g,uint8_t b) { bR_=r;bG_=g;bB_=b; }
    void setRadius(int32_t r) { radius_ = r; }
    void setElevation(int32_t e) { elevation_ = e; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        if (elevation_ > 0) {
            canvas.fillRoundRect(absX+elevation_, absY+elevation_, width(), height(), radius_, 0,0,0,60);
        }
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), radius_, br,bg,bb,ba);
        canvas.strokeRoundRect(absX, absY, width(), height(), radius_, 1, bR_,bG_,bB_,255);
    }
private:
    uint8_t bR_=229,bG_=229,bB_=234;
    int32_t radius_ = pt(theme::kCardRadius), elevation_ = 0;
};
}
