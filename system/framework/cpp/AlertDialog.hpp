// AlertDialog.hpp - ported from AlertDialog.java. The dark overlay
// rect uses hardcoded 480x800 dimensions, same as the original (it
// never queried real screen size either - matches source exactly,
// not a new limitation). show()/dismiss() control a visible_ flag
// checked at draw time, same as the original's boolean gate.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class AlertDialog : public View {
public:
    AlertDialog() { setBackgroundColor(0xFF262634); setSize(320,200); } // Paint.rgb(38,38,52)
    void setTitle(const std::string& t) { title_ = t; }
    void setMessage(const std::string& m) { message_ = m; }
    void setPositiveText(const std::string& t) { positiveText_ = t; }
    void setNegativeText(const std::string& t) { negativeText_ = t; }
    void setButtonColor(uint8_t r,uint8_t g,uint8_t b) { btnR_=r;btnG_=g;btnB_=b; }
    void show() { dialogVisible_ = true; }
    void dismiss() { dialogVisible_ = false; }
    bool isDialogVisible() const { return dialogVisible_; }

    using ClickCallback = void(*)(void*);
    void setOnPositiveCallback(ClickCallback cb, void* ctx) { posFn_=cb; posCtx_=ctx; }
    void setOnNegativeCallback(ClickCallback cb, void* ctx) { negFn_=cb; negCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t localY) override {
        int32_t btnH = 34, btnY = height()-50;
        if (localY < btnY || localY > btnY+btnH) return;
        int32_t bx = width()-20, btnW=90;
        if (!positiveText_.empty()) {
            if (localX >= bx-btnW && localX <= bx) { if (posFn_) posFn_(posCtx_); return; }
            bx -= btnW+8;
        }
        if (!negativeText_.empty()) {
            if (localX >= bx-btnW && localX <= bx) { if (negFn_) negFn_(negCtx_); return; }
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        if (!dialogVisible_) return;
        canvas.fillRect(0, 0, 480, 800, 0,0,0,160);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 16, br,bg,bb,ba);
        canvas.drawText(title_, absX+20, absY+32, 18.0f, 255,255,255);
        canvas.fillRect(absX, absY+44, width(), 1, 55,55,70,255);
        canvas.drawText(message_, absX+20, absY+70, 14.0f, 180,180,200);
        int32_t bx = absX+width()-20, btnW=90, btnH=34;
        if (!positiveText_.empty()) {
            canvas.fillRoundRect(bx-btnW, absY+height()-50, btnW, btnH, 8, btnR_,btnG_,btnB_,255);
            canvas.drawText(positiveText_, bx-btnW+10, absY+height()-28, 13.0f, 255,255,255);
            bx -= btnW+8;
        }
        if (!negativeText_.empty()) {
            canvas.fillRoundRect(bx-btnW, absY+height()-50, btnW, btnH, 8, 80,80,100,255);
            canvas.drawText(negativeText_, bx-btnW+10, absY+height()-28, 13.0f, 220,220,220);
        }
    }
private:
    std::string title_, message_, positiveText_="OK", negativeText_;
    uint8_t btnR_=80,btnG_=140,btnB_=255;
    bool dialogVisible_ = false;
    ClickCallback posFn_=nullptr; void* posCtx_=nullptr;
    ClickCallback negFn_=nullptr; void* negCtx_=nullptr;
};
}
