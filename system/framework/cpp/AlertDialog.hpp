// AlertDialog.hpp - ported from AlertDialog.java. The dark overlay
// rect uses hardcoded 480x800 dimensions, same as the original (it
// never queried real screen size either - matches source exactly,
// not a new limitation). show()/dismiss() control a visible_ flag
// checked at draw time, same as the original's boolean gate.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class AlertDialog : public View {
public:
    AlertDialog() { setBackgroundColor(0xFFFFFFFF); setSize(pt(290),pt(180)); } // Paint.rgb(38,38,52)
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
        const int32_t btnY = height()-pt(theme::kRow);
        if (localY < btnY) return;
        const bool two = !positiveText_.empty() && !negativeText_.empty();
        if (two && localX < width()/2) { if (negFn_) negFn_(negCtx_); return; }
        if (!positiveText_.empty()) { if (posFn_) posFn_(posCtx_); }
        else if (!negativeText_.empty()) { if (negFn_) negFn_(negCtx_); }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        if (!dialogVisible_) return;
        canvas.fillRect(0, 0, canvas.width(), canvas.height(), 0,0,0,100);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kCardRadius), br,bg,bb,ba);
        textCenter(canvas, title_, absX, absY+pt(16), width(), pt(22), float(pt(17)), theme::kText);
        textCenter(canvas, message_, absX, absY+pt(46), width(), pt(20), float(pt(13)), theme::kSecondary);
        const int32_t by = absY+height()-pt(theme::kRow), h = pt(theme::kRow);
        canvas.fillRect(absX, by, width(), 1, 198,198,200,255);
        const bool two = !positiveText_.empty() && !negativeText_.empty();
        const int32_t bw = two ? width()/2 : width();
        if (two) canvas.fillRect(absX+bw, by, 1, h, 198,198,200,255);
        if (!negativeText_.empty()) textCenter(canvas, negativeText_, absX, by, bw, h, float(pt(17)), theme::kBlue);
        if (!positiveText_.empty()) textCenter(canvas, positiveText_, absX+width()-bw, by, bw, h, float(pt(17)), {btnR_,btnG_,btnB_});
    }
private:
    std::string title_, message_, positiveText_="OK", negativeText_;
    uint8_t btnR_=0,btnG_=122,btnB_=255;
    bool dialogVisible_ = false;
    ClickCallback posFn_=nullptr; void* posCtx_=nullptr;
    ClickCallback negFn_=nullptr; void* negCtx_=nullptr;
};
}
