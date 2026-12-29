// ListView.hpp - ported from ListView.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class ListView : public View {
public:
    ListView() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(28,28,35)
    void addItem(const std::string& item) { items_.push_back(item); }
    void clearItems() { items_.clear(); selected_ = -1; }
    int32_t getSelected() const { return selected_; }
    std::string getSelectedItem() const { return (selected_>=0 && selected_<(int32_t)items_.size()) ? items_[selected_] : ""; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setItemHeight(int32_t h) { itemHeight_ = h; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        int32_t idx = localY / row();
        if (idx >= 0 && idx < (int32_t)items_.size()) {
            selected_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        const int32_t rh = row();
        for (int32_t i = 0; i < (int32_t)items_.size() && i*rh < height(); i++) {
            const int32_t iy = absY + i*rh;
            if (i == selected_) fill(canvas, absX, iy, width(), rh, 0, theme::kPressed);
            textAt(canvas, items_[i], absX+pt(theme::kMargin), iy, rh, ts(), {txR_,txG_,txB_});
            if (i < (int32_t)items_.size()-1) canvas.fillRect(absX+pt(theme::kMargin), iy+rh-1, width()-pt(theme::kMargin), 1, 198,198,200,255);
        }
    }
private:
    std::vector<std::string> items_;
    int32_t selected_ = -1;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    int32_t itemHeight_ = 0;
    int32_t row() const { return itemHeight_ > 0 ? itemHeight_ : pt(theme::kRow); }
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
