// ToggleButton.hpp - ported from ToggleButton.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ToggleButton : public View {
public:
    ToggleButton() = default;
    void setOn(bool o) { on_ = o; }
    bool isOn() const { return on_; }
    void toggle() { on_ = !on_; if (onChangedFn_) onChangedFn_(onChangedCtx_); }
    void setTextOn(const std::string& t) { textOn_ = t; }
    void setTextOff(const std::string& t) { textOff_ = t; }
    void setOnColor(uint8_t r,uint8_t g,uint8_t b) { onR_=r;onG_=g;onB_=b; }
    void setOffColor(uint8_t r,uint8_t g,uint8_t b) { offR_=r;offG_=g;offB_=b; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }
    void onClick() override { toggle(); View::onClick(); }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        if (on_) canvas.fillRoundRect(absX, absY, width(), height(), 10, onR_,onG_,onB_,255);
        else     canvas.fillRoundRect(absX, absY, width(), height(), 10, offR_,offG_,offB_,255);
        canvas.strokeRoundRect(absX, absY, width(), height(), 10, 1, 100,100,100,255);
        const std::string& txt = on_ ? textOn_ : textOff_;
        int32_t tx = absX + width()/2 - static_cast<int32_t>(txt.size() * textSize_ * 0.28f);
        int32_t ty = absY + static_cast<int32_t>(height()/2.0f + textSize_/3.0f);
        canvas.drawText(txt, tx, ty, textSize_, txR_, txG_, txB_);
    }
private:
    bool on_ = false;
    std::string textOn_ = "ON", textOff_ = "OFF";
    uint8_t txR_=255, txG_=255, txB_=255;
    float textSize_ = 15.0f;
    uint8_t onR_=40, onG_=120, onB_=40;
    uint8_t offR_=80, offG_=40, offB_=40;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
