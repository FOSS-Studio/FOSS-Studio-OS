// NavigationDrawer.hpp - ported from NavigationDrawer.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class NavigationDrawer : public View {
public:
    NavigationDrawer() { setBackgroundColor(0xFF161620); setSize(280,0); } // Paint.rgb(22,22,32)
    void setHeader(const std::string& h) { header_ = h; }
    void setSubtitle(const std::string& s) { subtitle_ = s; }
    void addMenuItem(const std::string& item) { menuItems_.push_back(item); }
    int32_t getSelected() const { return selected_; }
    void setSelected(int32_t i) { selected_ = i; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        int32_t hh = 100;
        if (localY < hh) return;
        int32_t idx = (localY - hh) / itemHeight_;
        if (idx >= 0 && idx < (int32_t)menuItems_.size()) {
            selected_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        int32_t hh = 100;
        canvas.fillRect(absX, absY, width(), hh, headerBgR_,headerBgG_,headerBgB_,255);
        canvas.drawText(header_, absX+16, absY+60, 18.0f, 255,255,255);
        if (!subtitle_.empty()) canvas.drawText(subtitle_, absX+16, absY+82, 13.0f, 180,200,230);
        for (int32_t i=0;i<(int32_t)menuItems_.size();i++) {
            int32_t iy = absY+hh+i*itemHeight_;
            if (i==selected_) canvas.fillRect(absX, iy, width(), itemHeight_, selR_,selG_,selB_,255);
            canvas.drawText(menuItems_[i], absX+20, iy+(int32_t)(itemHeight_/2.0f+5.0f), 15.0f, txR_,txG_,txB_);
            canvas.fillRect(absX, iy+itemHeight_-1, width(), 1, 40,40,55,255);
        }
    }
private:
    std::string header_, subtitle_;
    std::vector<std::string> menuItems_;
    int32_t selected_ = -1;
    uint8_t headerBgR_=30,headerBgG_=60,headerBgB_=120;
    uint8_t txR_=220,txG_=220,txB_=220;
    uint8_t selR_=40,selG_=80,selB_=160;
    int32_t itemHeight_ = 48;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
