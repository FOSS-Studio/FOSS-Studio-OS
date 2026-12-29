// BottomNavigationBar.hpp - ported from BottomNavigationBar.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class BottomNavigationBar : public View {
public:
    struct NavItem { std::string icon, label; };
    BottomNavigationBar() { setBackgroundColor(0xFFF9F9F9); setSize(0,pt(49)); } // Paint.rgb(22,22,32)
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
        canvas.fillRect(absX, absY, width(), 1, 198,198,200,255);
        if (items_.empty()) return;
        int32_t iw = width()/(int32_t)items_.size();
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t ix = absX+i*iw;
            bool active = (i==selected_);
            uint8_t r = active?acR_:inR_, g = active?acG_:inG_, b = active?acB_:inB_;
                        textCenter(canvas, items_[i].icon, ix, absY+pt(4), iw, pt(28), float(pt(22)), {r,g,b});
            const std::string& label = items_[i].label;
            textCenter(canvas, label, ix, absY+pt(32), iw, pt(14), float(pt(theme::kCaption)), {r,g,b});
        }
    }
private:
    std::vector<NavItem> items_;
    int32_t selected_ = 0;
    uint8_t acR_=0,acG_=122,acB_=255;
    uint8_t inR_=142,inG_=142,inB_=147;
    
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
