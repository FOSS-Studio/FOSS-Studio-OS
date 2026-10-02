// SnackbarView.hpp - ported from Snackbar.java's private SnackView
// inner class ONLY. The outer Snackbar.show()/Thread.sleep() timing
// logic is NOT ported - it blocks the render thread in the original
// and has no equivalent scheduler here yet. Show/hide timing is left
// to whoever uses this (add to a Window, remove after some external
// timer/next frame - no timer API exists yet to automate it).
//
// TAP TO DISMISS: tapping anywhere on the snackbar hides it
// immediately (setVisible(false)), after firing the action callback
// if one is set and present - matches typical snackbar UX (tapping
// the action performs it AND dismisses), and also lets a snackbar
// with no action still be dismissed early by tapping it.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class SnackbarView : public View {
public:
    SnackbarView() { setBackgroundColor(0xFF32323C); } // Paint.rgb(50,50,60)
    void setText(const std::string& t) { text_ = t; }
    void setActionText(const std::string& a) { action_ = a; hasAction_ = true; }

    using ClickCallback = void(*)(void*);
    void setOnActionCallback(ClickCallback cb, void* ctx) { actionFn_=cb; actionCtx_=ctx; }

    void onClick() override {
        if (hasAction_ && actionFn_) actionFn_(actionCtx_);
        setVisible(false);
        View::onClick();
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 8, br,bg,bb,ba);
        canvas.drawText(text_, absX+16, absY+(int32_t)(height()/2.0f+5.0f), 14.0f, 255,255,255);
        if (hasAction_) {
            int32_t ax = absX+width()-(int32_t)(action_.size()*9)-16;
            canvas.drawText(action_, ax, absY+(int32_t)(height()/2.0f+5.0f), 14.0f, 100,180,255);
        }
    }
private:
    std::string text_, action_;
    bool hasAction_ = false;
    ClickCallback actionFn_=nullptr; void* actionCtx_=nullptr;
};
}
