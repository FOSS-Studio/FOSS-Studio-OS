// EditText.hpp - ported from EditText.java. Text INPUT (typing) isn't
// wired - no keyboard/input-event system exists in our scope yet.
// setText()/getText() work via API; draw() shows text/hint/cursor
// exactly like the original.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class EditText : public View {
public:
    EditText() { setBackgroundColor(0xFF232328); } // Paint.rgb(35,35,40)
    void setText(const std::string& t) { text_ = t; }
    const std::string& getText() const { return text_; }
    void setHint(const std::string& h) { hint_ = h; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setHintColor(uint8_t r,uint8_t g,uint8_t b) { hR_=r;hG_=g;hB_=b; }
    void setTextSize(float s) { textSize_ = s; }
    void setPassword(bool p) { password_ = p; }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 8, br,bg,bb,ba);
        canvas.strokeRoundRect(absX, absY, width(), height(), 8, 1, bR_,bG_,bB_,255);
        std::string display = text_.empty() ? hint_ : (password_ ? std::string(text_.size(), '*') : text_);
        uint8_t r = text_.empty() ? hR_ : txR_, g = text_.empty() ? hG_ : txG_, b = text_.empty() ? hB_ : txB_;
        canvas.drawText(display, absX+10, absY+(int32_t)(height()/2.0f+textSize_/3.0f), textSize_, r,g,b);
        if (!text_.empty()) {
            int32_t cx = absX+10+(int32_t)(text_.size()*textSize_*0.55f);
            canvas.fillRect(cx, absY+8, 2, height()-16, 100,180,255,255);
        }
    }
private:
    std::string text_, hint_;
    uint8_t txR_=255,txG_=255,txB_=255;
    uint8_t hR_=120,hG_=120,hB_=120;
    uint8_t bR_=80,bG_=80,bB_=80;
    float textSize_ = 16.0f;
    bool password_ = false;
};
}
