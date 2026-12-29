// NavigationDrawer.hpp - ported from NavigationDrawer.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class NavigationDrawer : public View {
public:
    NavigationDrawer() { setBackgroundColor(0xFFF2F2F7); setSize(pt(280),0); } // Paint.rgb(22,22,32)
    void setHeader(const std::string& h) { header_ = h; }
    void setSubtitle(const std::string& s) { subtitle_ = s; }
    void addMenuItem(const std::string& item) { menuItems_.push_back(item); }
    int32_t getSelected() const { return selected_; }
    void setSelected(int32_t i) { selected_ = i; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        int32_t hh = pt(100);
        if (localY < hh) return;
        int32_t idx = (localY - hh) / itemHeight_;
        if (idx >= 0 && idx < (int32_t)menuItems_.size()) {
            selected_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        int32_t hh = pt(100);
        canvas.fillRect(absX, absY, width(), hh, headerBgR_,headerBgG_,headerBgB_,255);
        textAt(canvas, header_, absX+pt(16), absY+pt(36), pt(34), float(pt(28)), theme::kText);
        if (!subtitle_.empty()) textAt(canvas, subtitle_, absX+pt(16), absY+pt(72), pt(20), float(pt(15)), theme::kSecondary);
        for (int32_t i=0;i<(int32_t)menuItems_.size();i++) {
            int32_t iy = absY+hh+i*itemHeight_;
            if (i==selected_) canvas.fillRect(absX, iy, width(), itemHeight_, selR_,selG_,selB_,255);
            textAt(canvas, menuItems_[i], absX+pt(16), iy, itemHeight_, float(pt(17)), {txR_,txG_,txB_});
            canvas.fillRect(absX, iy+itemHeight_-1, width(), 1, 198,198,200,255);
        }
    }
private:
    std::string header_, subtitle_;
    std::vector<std::string> menuItems_;
    int32_t selected_ = -1;
    uint8_t headerBgR_=242,headerBgG_=242,headerBgB_=247;
    uint8_t txR_=0,txG_=0,txB_=0;
    uint8_t selR_=209,selG_=209,selB_=214;
    int32_t itemHeight_ = pt(theme::kRow);
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
