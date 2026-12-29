// EditText.hpp - ported from EditText.java. Text INPUT (typing) isn't
// wired - no keyboard/input-event system exists in our scope yet.
// setText()/getText() work via API; draw() shows text/hint/cursor
// exactly like the original.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class EditText : public View {
public:
    EditText() { setBackgroundColor(0xFFE5E5EA); } // Paint.rgb(35,35,40)
    void setText(const std::string& t) { text_ = t; }
    const std::string& getText() const { return text_; }
    void setHint(const std::string& h) { hint_ = h; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setHintColor(uint8_t r,uint8_t g,uint8_t b) { hR_=r;hG_=g;hB_=b; }
    void setTextSize(float s) { textSize_ = s; }
    void setPassword(bool p) { password_ = p; }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kRadius), br,bg,bb,ba);
                std::string display = text_.empty() ? hint_ : (password_ ? std::string(text_.size(), '*') : text_);
        uint8_t r = text_.empty() ? hR_ : txR_, g = text_.empty() ? hG_ : txG_, b = text_.empty() ? hB_ : txB_;
        textAt(canvas, display, absX+pt(10), absY, height(), ts(), {r,g,b});
        if (!text_.empty()) {
            int32_t cx = absX+pt(10)+Canvas::measureText(display, ts());
            canvas.fillRect(cx, absY+pt(8), pt(2), height()-pt(16), 0,122,255,255);
        }
    }
private:
    std::string text_, hint_;
    uint8_t txR_=0,txG_=0,txB_=0;
    uint8_t hR_=142,hG_=142,hB_=147;
    uint8_t bR_=80,bG_=80,bB_=80;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    bool password_ = false;
};
}
