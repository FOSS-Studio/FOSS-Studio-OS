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
#include "Canvas.hpp"
namespace rootos {
class PopupMenu : public View {
public:
    PopupMenu() { setBackgroundColor(0xFF232330); setSize(180,0); } // Paint.rgb(35,35,48)
    void addItem(const std::string& item) { items_.push_back(item); setSize(width(), (int32_t)items_.size()*itemHeight_+8); }
    void clearItems() { items_.clear(); setSize(width(), 0); }
    int32_t getSelectedIndex() const { return selectedIndex_; }
    std::string getSelectedItem() const { return selectedIndex_>=0 ? items_[selectedIndex_] : ""; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        int32_t idx = (localY - 4) / itemHeight_;
        if (idx >= 0 && idx < (int32_t)items_.size()) {
            selectedIndex_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        canvas.fillRoundRect(absX+4, absY+4, width(), height(), 8, 0,0,0,80);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 8, br,bg,bb,ba);
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t iy = absY+4+i*itemHeight_;
            canvas.drawText(items_[i], absX+16, iy+(int32_t)(itemHeight_/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
            if (i < (int32_t)items_.size()-1) canvas.fillRect(absX+8, iy+itemHeight_-1, width()-16, 1, 50,50,65,255);
        }
    }
private:
    std::vector<std::string> items_;
    int32_t itemHeight_ = 40;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 14.0f;
    int32_t selectedIndex_ = -1;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
