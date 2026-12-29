// FloatingActionButton.hpp - ported from FloatingActionButton.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class FloatingActionButton : public View {
public:
    FloatingActionButton() { setBackgroundColor(0xFF007AFF); setSize(pt(56),pt(56)); } // Paint.rgb(80,140,255)
    void setIcon(const std::string& i) { icon_ = i; }
    void setIconColor(uint8_t r,uint8_t g,uint8_t b) { icR_=r;icG_=g;icB_=b; }
    void setElevation(int32_t e) { elevation_ = e; }

    using ClickCallback = void(*)(void*);
    void setOnClickCb(ClickCallback cb, void* ctx) { clickFn_=cb; clickCtx_=ctx; }
    void onClick() override { if (clickFn_) clickFn_(clickCtx_); View::onClick(); }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t cx = absX + width()/2, cy = absY + height()/2, r = width()/2;
        if (elevation_ > 0) canvas.fillCircle(cx+elevation_/2, cy+elevation_, r, 0,0,0,70);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillCircle(cx, cy, r, br,bg,bb,ba);
        textCenter(canvas, icon_, absX, absY, width(), height(), iconSize_ > 0 ? iconSize_ : float(pt(26)), {icR_,icG_,icB_});
    }
private:
    std::string icon_ = "+";
    uint8_t icR_=255,icG_=255,icB_=255;
    float iconSize_ = 0.0f;
    int32_t elevation_ = 6;
    ClickCallback clickFn_=nullptr; void* clickCtx_=nullptr;
};
}
