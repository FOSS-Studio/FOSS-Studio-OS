// CheckBox.hpp
//
// Ported from framework/src/CheckBox.java.
//
// onChanged (a Java Runnable, fired from toggle()) maps to the same
// function-pointer + context pattern already used for View::onClick
// (see View.hpp) - no RootC-side lookup table needed, same reasoning
// as before.
//
// CLICK MAPPING: the original CheckBox.java doesn't override
// onTouchEvent/performClick itself - toggle() is a public method
// presumably wired to a click somewhere else (a listener set up by
// whoever uses the CheckBox). Given the "click = toggle" behavior is
// the obvious expected UX for a checkbox, and we simplified touch
// handling to plain clicks (see the "click" decision), onClick() here
// calls toggle() directly - this is a reasonable interpretation, not
// a literal line-for-line port, since the original never shows this
// wiring explicitly.
//
// draw() does NOT call View::draw() first - matches the original
// CheckBox.drawRelative(), which draws the box/check/text directly
// without painting a background (same pattern as Divider).
//
// Border color (120,120,120) and stroke width (2px) are hardcoded -
// the original has no setter for either, and no strokeWidth field
// exists anywhere in Paint.java (see render.c's canvas_draw_round_rect_stroke
// notes - strokeWidth is an addition with no original value to match).

#pragma once

#include <cstdint>
#include <string>

#include "View.hpp"
#include "Canvas.hpp"

namespace rootos {

class CheckBox : public View {
public:
    CheckBox() = default;

    void setChecked(bool c) { checked_ = c; }
    bool isChecked() const { return checked_; }

    // Flips checked state and fires the onChanged callback, if set -
    // matches the original's toggle().
    void toggle() {
        checked_ = !checked_;
        if (onChangedFn_) onChangedFn_(onChangedCtx_);
    }

    void setText(const std::string& t) { text_ = t; }
    void setTextColor(uint8_t r, uint8_t g, uint8_t b) { txR_ = r; txG_ = g; txB_ = b; }
    void setCheckColor(uint8_t r, uint8_t g, uint8_t b) { ckR_ = r; ckG_ = g; ckB_ = b; }

    using ChangeCallback = void (*)(void* context);
    void setOnChangedCallback(ChangeCallback cb, void* context) {
        onChangedFn_ = cb;
        onChangedCtx_ = context;
    }

    // Click toggles the checkbox (see class-level note on this
    // interpretation), then still runs any plain onClick handler too.
    void onClick() override {
        toggle();
        View::onClick();
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        static constexpr int32_t kBoxSize = 20;
        static constexpr int32_t kBorderRadius = 4;
        static constexpr int32_t kBorderStroke = 2;
        static constexpr int32_t kCheckRadius = 3;

        int32_t boxY = absY + (height() - kBoxSize) / 2;

        canvas.strokeRoundRect(absX, boxY, kBoxSize, kBoxSize,
                                kBorderRadius, kBorderStroke,
                                120, 120, 120, 255); // fixed border gray, matches original

        if (checked_) {
            canvas.fillRoundRect(absX + 3, boxY + 3, kBoxSize - 6, kBoxSize - 6,
                                  kCheckRadius, ckR_, ckG_, ckB_, 255);
        }

        if (!text_.empty()) {
            int32_t ty = absY + static_cast<int32_t>(height() / 2.0f + textSize_ / 3.0f);
            canvas.drawText(text_, absX + kBoxSize + 8, ty, textSize_, txR_, txG_, txB_);
        }
    }

private:
    bool checked_ = false;
    std::string text_;
    uint8_t txR_ = 220, txG_ = 220, txB_ = 220; // default light gray, matches Paint.rgb(220,220,220)
    float textSize_ = 15.0f;
    uint8_t ckR_ = 80, ckG_ = 140, ckB_ = 255;  // default blue, matches Paint.rgb(80,140,255)

    ChangeCallback onChangedFn_  = nullptr;
    void*          onChangedCtx_ = nullptr;
};

} // namespace rootos
