// BottomNavigationBar.hpp - ported from BottomNavigationBar.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class BottomNavigationBar : public View {
public:
    struct NavItem { std::string icon, label; };
    BottomNavigationBar() { setBackgroundColor(0xFF161620); setSize(0,60); } // Paint.rgb(22,22,32)
    void addItem(const std::string& icon, const std::string& label) { items_.push_back({icon,label}); }
    int32_t getSelected() const { return selected_; }
    void setSelected(int32_t i) { if (i>=0 && i<(int32_t)items_.size()) selected_=i; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t) override {
        if (items_.empty()) return;
        int32_t iw = width()/(int32_t)items_.size();
        int32_t idx = localX/iw;
        if (idx>=0 && idx<(int32_t)items_.size()) { selected_=idx; if (onChangedFn_) onChangedFn_(onChangedCtx_); }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        canvas.fillRect(absX, absY, width(), 1, 45,45,60,255);
        if (items_.empty()) return;
        int32_t iw = width()/(int32_t)items_.size();
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t ix = absX+i*iw;
            bool active = (i==selected_);
            uint8_t r = active?acR_:inR_, g = active?acG_:inG_, b = active?acB_:inB_;
            if (active) canvas.fillRect(ix+iw/2-16, absY, 32, 3, acR_,acG_,acB_,255);
            canvas.drawText(items_[i].icon, ix+iw/2-10, absY+26, 20.0f, r,g,b);
            const std::string& label = items_[i].label;
            canvas.drawText(label, ix+iw/2-(int32_t)(label.size()*labelSize_*0.28f), absY+46, labelSize_, r,g,b);
        }
    }
private:
    std::vector<NavItem> items_;
    int32_t selected_ = 0;
    uint8_t acR_=80,acG_=140,acB_=255;
    uint8_t inR_=120,inG_=120,inB_=140;
    float labelSize_ = 11.0f;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
