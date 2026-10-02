// TabView.hpp - ported from TabView.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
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

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        if (tabs_.empty()) return;
        int32_t tw = width()/(int32_t)tabs_.size();
        for (int32_t i=0;i<(int32_t)tabs_.size();i++) {
            int32_t tx = absX + i*tw;
            bool active = (i==selected_);
            if (active) canvas.fillRect(tx, absY, tw, height(), acR_,acG_,acB_,255);
            const std::string& label = tabs_[i];
            int32_t lx = tx+tw/2-(int32_t)(label.size()*textSize_*0.28f);
            canvas.drawText(label, lx, absY+(int32_t)(height()/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
            if (active) canvas.fillRect(tx, absY+height()-3, tw, 3, indR_,indG_,indB_,255);
        }
    }
private:
    std::vector<std::string> tabs_;
    int32_t selected_ = 0;
    uint8_t acR_=80,acG_=140,acB_=255;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 14.0f;
    uint8_t indR_=80,indG_=140,indB_=255;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
