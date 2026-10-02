// Switch.hpp - ported from Switch.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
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

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t tw=44, th=24, ty = absY + (height()-th)/2;
        if (on_) canvas.fillRoundRect(absX, ty, tw, th, th/2, onR_,onG_,onB_,255);
        else     canvas.fillRoundRect(absX, ty, tw, th, th/2, offR_,offG_,offB_,255);
        int32_t tx = on_ ? (absX + tw - th + 2) : (absX + 2);
        canvas.fillCircle(tx + th/2 - 2, ty + th/2, th/2 - 3, 255,255,255,255);
        if (!text_.empty()) {
            int32_t ty2 = absY + static_cast<int32_t>(height()/2.0f + textSize_/3.0f);
            canvas.drawText(text_, absX + tw + 10, ty2, textSize_, txR_, txG_, txB_);
        }
    }
private:
    bool on_ = false;
    std::string text_;
    uint8_t txR_=220, txG_=220, txB_=220;
    float textSize_ = 15.0f;
    uint8_t onR_=80, onG_=140, onB_=255;
    uint8_t offR_=80, offG_=80, offB_=80;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
