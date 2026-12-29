// GridView.hpp - ported from GridView.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class GridView : public View {
public:
    GridView() { setBackgroundColor(0xFFF2F2F7); } // Paint.rgb(28,28,35)
    void addItem(const std::string& item) { items_.push_back(item); }
    void setColumns(int32_t c) { columns_ = c; }
    int32_t getSelected() const { return selected_; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t localY) override {
        int32_t cellW = (width()-(columns_+1)*gap_)/columns_;
        int32_t cellH = cellW;
        int32_t col = (localX - gap_) / (cellW+gap_);
        int32_t row = (localY - gap_) / (cellH+gap_);
        int32_t idx = row*columns_ + col;
        if (idx >= 0 && idx < (int32_t)items_.size()) {
            selected_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(15)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        int32_t cellW = (width()-(columns_+1)*gap_)/columns_;
        int32_t cellH = cellW;
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t col=i%columns_, row=i/columns_;
            int32_t cx=absX+gap_+col*(cellW+gap_), cy=absY+gap_+row*(cellH+gap_);
            if (cy > absY+height()) break;
            bool sel = (i==selected_);
            fill(canvas, cx, cy, cellW, cellH, pt(theme::kRadius), sel ? theme::kPressed : theme::kSurface);
            textCenter(canvas, items_[i], cx, cy, cellW, cellH, ts(), {txR_,txG_,txB_});
        }
    }
private:
    std::vector<std::string> items_;
    int32_t columns_ = 3;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    int32_t gap_ = 4;
    int32_t selected_ = -1;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
