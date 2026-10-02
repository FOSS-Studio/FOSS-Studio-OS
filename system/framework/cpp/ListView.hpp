// ListView.hpp - ported from ListView.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ListView : public View {
public:
    ListView() { setBackgroundColor(0xFF1C1C23); } // Paint.rgb(28,28,35)
    void addItem(const std::string& item) { items_.push_back(item); }
    void clearItems() { items_.clear(); selected_ = -1; }
    int32_t getSelected() const { return selected_; }
    std::string getSelectedItem() const { return (selected_>=0 && selected_<(int32_t)items_.size()) ? items_[selected_] : ""; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setItemHeight(int32_t h) { itemHeight_ = h; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        int32_t idx = localY / itemHeight_;
        if (idx >= 0 && idx < (int32_t)items_.size()) {
            selected_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        int32_t visibleItems = height() / itemHeight_;
        for (int32_t i = 0; i < (int32_t)items_.size() && i <= visibleItems; i++) {
            int32_t iy = absY + i*itemHeight_;
            if (iy > absY + height()) break;
            if (i == selected_) canvas.fillRect(absX, iy, width(), itemHeight_, 40,80,140,255);
            canvas.drawText(items_[i], absX+12, iy+(int32_t)(itemHeight_/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
            if (i < (int32_t)items_.size()-1) canvas.fillRect(absX, iy+itemHeight_-1, width(), 1, 50,50,60,255);
        }
    }
private:
    std::vector<std::string> items_;
    int32_t selected_ = -1;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 15.0f;
    int32_t itemHeight_ = 44;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
