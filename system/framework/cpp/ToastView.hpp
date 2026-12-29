// ToastView.hpp - ported from Toast.java's private ToastView inner
// class ONLY. Same note as SnackbarView - outer show()/Thread.sleep()
// timing logic not ported (no scheduler exists yet). The original's
// own comment even admits removal isn't implemented
// ("requer suporte futuro de removeView") - so this was incomplete
// in the Java version too, not a regression introduced here.
//
// TAP TO DISMISS: tapping the toast hides it immediately
// (setVisible(false)) - the app still decides WHEN to show it (no
// auto-timer), but the person looking at it can dismiss it early by
// tapping, which is the decided middle ground between "fully manual"
// and "needs a timer we don't have yet".
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class ToastView : public View {
public:
    ToastView() { setBackgroundColor(0xC81E1E1E); } // Paint.argb(200,30,30,30)
    void setText(const std::string& t) { text_ = t; }

    void onClick() override {
        setVisible(false);
        View::onClick();
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), height()/2, br,bg,bb,ba);
        textCenter(canvas, text_, absX, absY, width(), height(), float(pt(15)), theme::kWhite);
    }
private:
    std::string text_;
};
}
