// GridView.hpp - ported from GridView.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class GridView : public View {
public:
    GridView() { setBackgroundColor(0xFF1C1C23); } // Paint.rgb(28,28,35)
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

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        int32_t cellW = (width()-(columns_+1)*gap_)/columns_;
        int32_t cellH = cellW;
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t col=i%columns_, row=i/columns_;
            int32_t cx=absX+gap_+col*(cellW+gap_), cy=absY+gap_+row*(cellH+gap_);
            if (cy > absY+height()) break;
            bool sel = (i==selected_);
            canvas.fillRoundRect(cx, cy, cellW, cellH, 8, sel?40:38, sel?80:38, sel?140:48, 255);
            canvas.drawText(items_[i], cx+6, cy+cellH/2+(int32_t)(textSize_/3.0f), textSize_, txR_,txG_,txB_);
        }
    }
private:
    std::vector<std::string> items_;
    int32_t columns_ = 3;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 13.0f;
    int32_t gap_ = 4;
    int32_t selected_ = -1;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
