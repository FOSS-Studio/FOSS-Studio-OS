// TabView.hpp - ported from TabView.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class TabView : public View {
public:
    TabView() { setBackgroundColor(0xFF1C1C26); } // Paint.rgb(28,28,38)
    void addTab(const std::string& label) { tabs_.push_back(label); }
    int32_t getSelected() const { return selected_; }
    std::string getSelectedTab() const { return tabs_.empty()?"":tabs_[selected_]; }
    void setSelected(int32_t i) { if (i>=0 && i<(int32_t)tabs_.size()) selected_=i; }

    using ChangeCallback = void(*)(void*);
    void setOnTabChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t) override {
        if (tabs_.empty()) return;
        int32_t tw = width()/(int32_t)tabs_.size();
        int32_t idx = localX / tw;
        if (idx >= 0 && idx < (int32_t)tabs_.size()) {
            selected_ = idx;
            if (onChangedFn_) onChangedFn_(onChangedCtx_);
        }
    }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(15)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        if (tabs_.empty()) return;
        fill(canvas, absX, absY, width(), height(), pt(9), theme::kFill);
        const int32_t tw = width()/(int32_t)tabs_.size(), m = pt(2);
        for (int32_t i=0;i<(int32_t)tabs_.size();i++) {
            const int32_t tx = absX + i*tw;
            if (i == selected_) fill(canvas, tx+m, absY+m, tw-2*m, height()-2*m, pt(7), theme::kSurface);
            textCenter(canvas, tabs_[i], tx, absY, tw, height(), ts(), {txR_,txG_,txB_});
        }
    }
private:
    std::vector<std::string> tabs_;
    int32_t selected_ = 0;
    uint8_t acR_=80,acG_=140,acB_=255;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    uint8_t indR_=80,indG_=140,indB_=255;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
