// SeekBar.hpp - ported from SeekBar.java. Drag-to-change isn't wired
// (no move/drag events in our simplified click model) - value is
// settable via API; onClickAt is overridden so at least a TAP on the
// track jumps the value to that position, a reasonable substitute.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class SeekBar : public View {
public:
    SeekBar() = default;
    void setValue(int32_t v) { value_ = v < min_ ? min_ : (v > max_ ? max_ : v); }
    int32_t getValue() const { return value_; }
    void setMin(int32_t m) { min_ = m; }
    void setMax(int32_t m) { max_ = m; }
    void setFillColor(uint8_t r,uint8_t g,uint8_t b) { fR_=r;fG_=g;fB_=b; }
    void setThumbColor(uint8_t r,uint8_t g,uint8_t b) { thR_=r;thG_=g;thB_=b; }
    void setShowValue(bool s) { showValue_ = s; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t) override {
        float pct = width() > 0 ? (float)localX / (float)width() : 0.0f;
        if (pct < 0) pct = 0;
        if (pct > 1) pct = 1;
        setValue(min_ + (int32_t)(pct * (max_ - min_)));
        if (onChangedFn_) onChangedFn_(onChangedCtx_);
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t th=pt(4), ty = absY + (height()-th)/2;
        canvas.fillRoundRect(absX, ty, width(), th, th/2, tR_,tG_,tB_,255);
        float pct = (max_ != min_) ? (float)(value_-min_)/(float)(max_-min_) : 0.0f;
        int32_t fw = (int32_t)(width() * pct);
        if (fw > 0) canvas.fillRoundRect(absX, ty, fw, th, th/2, fR_,fG_,fB_,255);
        int32_t tx = absX + fw, tr = pt(14);
        canvas.fillCircle(tx, absY + height()/2 + pt(1), tr, 0,0,0,40);
        canvas.fillCircle(tx, absY + height()/2, tr, thR_,thG_,thB_,255);
        if (showValue_) {
            textAt(canvas, std::to_string(value_), absX + width() + pt(16), absY, height(), float(pt(13)), theme::kSecondary);
        }
    }
private:
    int32_t value_ = 50, min_ = 0, max_ = 100;
    uint8_t tR_=229,tG_=229,tB_=234;
    uint8_t fR_=0,fG_=122,fB_=255;
    uint8_t thR_=255,thG_=255,thB_=255;
    bool showValue_ = true;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
