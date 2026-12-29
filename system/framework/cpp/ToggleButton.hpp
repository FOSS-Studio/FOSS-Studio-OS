// ToggleButton.hpp - ported from ToggleButton.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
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

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t r = pt(theme::kRadius);
        if (on_) canvas.fillRoundRect(absX, absY, width(), height(), r, onR_,onG_,onB_,255);
        else     canvas.fillRoundRect(absX, absY, width(), height(), r, offR_,offG_,offB_,255);
        const std::string& txt = on_ ? textOn_ : textOff_;
        textCenter(canvas, txt, absX, absY, width(), height(), ts(), {txR_, txG_, txB_});
    }
private:
    bool on_ = false;
    std::string textOn_ = "ON", textOff_ = "OFF";
    uint8_t txR_=255, txG_=255, txB_=255;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    uint8_t onR_=0, onG_=122, onB_=255;
    uint8_t offR_=142, offG_=142, offB_=147;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
