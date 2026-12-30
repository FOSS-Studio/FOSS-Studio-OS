// Switch.hpp - ported from Switch.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class Switch : public View {
public:
    Switch() = default;
    void setOn(bool o) { on_ = o; }
    bool isOn() const { return on_; }
    void toggle() { on_ = !on_; if (onChangedFn_) onChangedFn_(onChangedCtx_); }
    void setText(const std::string& t) { text_ = t; }
    void setOnColor(uint8_t r,uint8_t g,uint8_t b) { onR_=r;onG_=g;onB_=b; }
    void setOffColor(uint8_t r,uint8_t g,uint8_t b) { offR_=r;offG_=g;offB_=b; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }
    void onClick() override { toggle(); View::onClick(); }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    // Com rotulo, como uma linha do iOS: texto a esquerda e a chave no canto direito.
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t tw = pt(51), th = pt(31), m = pt(2), r = th/2 - m;
        const int32_t x = text_.empty() ? absX : absX + width() - tw, y = absY + (height() - th)/2;
        if (on_) canvas.fillRoundRect(x, y, tw, th, th/2, onR_,onG_,onB_,255);
        else     canvas.fillRoundRect(x, y, tw, th, th/2, offR_,offG_,offB_,255);
        const int32_t cx = on_ ? x + tw - th/2 : x + th/2, cy = y + th/2;
        canvas.fillCircle(cx, cy + m, r, 0,0,0,40);
        canvas.fillCircle(cx, cy, r, 255,255,255,255);
        if (!text_.empty()) textAt(canvas, text_, absX, absY, height(), ts(), {txR_, txG_, txB_});
    }
private:
    bool on_ = false;
    std::string text_;
    uint8_t txR_=0, txG_=0, txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    uint8_t onR_=52, onG_=199, onB_=89;
    uint8_t offR_=209, offG_=209, offB_=214;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
