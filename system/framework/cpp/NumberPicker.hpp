// NumberPicker.hpp - ported from NumberPicker.java. The -/+ buttons
// are drawn but hit-testing which one was tapped uses onClickAt
// (left half = decrement, right half = increment) - a reasonable
// interpretation since the original never wires up which button
// does what either (no per-button click regions defined there).
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class NumberPicker : public View {
public:
    NumberPicker() = default;
    void setValue(int32_t v) { value_ = v < min_ ? min_ : (v > max_ ? max_ : v); }
    int32_t getValue() const { return value_; }
    void setMin(int32_t m) { min_ = m; }
    void setMax(int32_t m) { max_ = m; }
    void setStep(int32_t s) { step_ = s; }
    void increment() { setValue(value_ + step_); if (onChangedFn_) onChangedFn_(onChangedCtx_); }
    void decrement() { setValue(value_ - step_); if (onChangedFn_) onChangedFn_(onChangedCtx_); }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t) override {
        if (localX < pt(theme::kRow)) decrement();
        else if (localX > width() - pt(theme::kRow)) increment();
    }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(20)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t bw = pt(theme::kRow);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kRadius), br,bg,bb,ba);
        fill(canvas, absX+pt(2), absY+pt(2), bw, height()-pt(4), pt(8), theme::kFill);
        fill(canvas, absX+width()-bw-pt(2), absY+pt(2), bw, height()-pt(4), pt(8), theme::kFill);
        textCenter(canvas, "-", absX+pt(2), absY, bw, height(), float(pt(22)), theme::kBlue);
        textCenter(canvas, "+", absX+width()-bw-pt(2), absY, bw, height(), float(pt(22)), theme::kBlue);
        textCenter(canvas, std::to_string(value_), absX, absY, width(), height(), ts(), {txR_,txG_,txB_});
    }
private:
    int32_t value_=0, min_=0, max_=100, step_=1;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
