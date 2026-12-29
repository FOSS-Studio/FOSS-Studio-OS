// PopupMenu.hpp - ported from PopupMenu.java. Drawn as a plain
// in-tree view (no true overlay/z-order popup positioning system
// exists yet) - the visual (shadow, items, dividers) is faithful,
// but it doesn't float above other content automatically; caller
// controls visibility/position like any other View.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class PopupMenu : public View {
public:
    PopupMenu() { setBackgroundColor(0xFFFFFFFF); setSize(pt(200),0); } // Paint.rgb(35,35,48)
    void addItem(const std::string& item) { items_.push_back(item); setSize(width(), (int32_t)items_.size()*row()+8); }
    void clearItems() { items_.clear(); setSize(width(), 0); }
    int32_t getSelectedIndex() const { return selectedIndex_; }
    std::string getSelectedItem() const { return selectedIndex_>=0 ? items_[selectedIndex_] : ""; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        int32_t idx = (localY - 4) / row();
        if (idx >= 0 && idx < (int32_t)items_.size()) {
            selectedIndex_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        canvas.fillRoundRect(absX+pt(3), absY+pt(3), width(), height(), pt(theme::kCardRadius), 0,0,0,40);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kCardRadius), br,bg,bb,ba);
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t iy = absY+4+i*row();
            textAt(canvas, items_[i], absX+pt(theme::kMargin), iy, row(), ts(), {txR_,txG_,txB_});
            if (i < (int32_t)items_.size()-1) canvas.fillRect(absX+8, iy+row()-1, width()-16, 1, 198,198,200,255);
        }
    }
private:
    std::vector<std::string> items_;
    static int32_t row() { return pt(theme::kRow); }
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    int32_t selectedIndex_ = -1;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
