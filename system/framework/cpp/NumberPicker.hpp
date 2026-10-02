// NumberPicker.hpp - ported from NumberPicker.java. The -/+ buttons
// are drawn but hit-testing which one was tapped uses onClickAt
// (left half = decrement, right half = increment) - a reasonable
// interpretation since the original never wires up which button
// does what either (no per-button click regions defined there).
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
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
        if (localX < 40) decrement();
        else if (localX > width() - 40) increment();
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t bw = 40;
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 8, br,bg,bb,ba);
        canvas.fillRoundRect(absX+2, absY+2, bw, height()-4, 6, 55,55,70,255);
        canvas.drawText("-", absX+12, absY + (int32_t)(height()/2.0f+8.0f), 22.0f, 200,200,200);
        std::string sv = std::to_string(value_);
        int32_t tx = absX + width()/2 - (int32_t)(sv.size()*textSize_*0.28f);
        canvas.drawText(sv, tx, absY+(int32_t)(height()/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
        canvas.fillRoundRect(absX+width()-bw-2, absY+2, bw, height()-4, 6, 55,55,70,255);
        canvas.drawText("+", absX+width()-bw+6, absY+(int32_t)(height()/2.0f+8.0f), 22.0f, 200,200,200);
    }
private:
    int32_t value_=0, min_=0, max_=100, step_=1;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 18.0f;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
