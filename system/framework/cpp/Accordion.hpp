// Accordion.hpp - ported from Accordion.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class Accordion : public View {
public:
    struct Item { std::string title, content; bool expanded=false; };
    Accordion() { setBackgroundColor(0xFF1C1C28); } // Paint.rgb(28,28,40)
    void addItem(const std::string& title, const std::string& content) {
        items_.push_back({title, content, false});
        recalcHeight();
    }
    void toggleItem(int32_t i) {
        if (i>=0 && i<(int32_t)items_.size()) { items_[i].expanded = !items_[i].expanded; recalcHeight(); }
    }

    void onClickAt(int32_t, int32_t localY) override {
        int32_t cy = 0;
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            if (localY >= cy && localY < cy+headerH_) { toggleItem(i); return; }
            cy += headerH_;
            if (items_[i].expanded) cy += contentH_;
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t cy = absY;
        for (auto& it : items_) {
            canvas.fillRect(absX, cy, width(), headerH_, hR_,hG_,hB_,255);
            std::string label = (it.expanded ? "\xE2\x96\xBC " : "\xE2\x96\xB6 ") + it.title;
            canvas.drawText(label, absX+14, cy+(int32_t)(headerH_/2.0f+5.0f), 14.0f, txR_,txG_,txB_);
            canvas.fillRect(absX, cy+headerH_-1, width(), 1, 50,50,68,255);
            cy += headerH_;
            if (it.expanded) {
                canvas.fillRect(absX, cy, width(), contentH_, cR_,cG_,cB_,255);
                canvas.drawText(it.content, absX+20, cy+(int32_t)(contentH_/2.0f+5.0f), 13.0f, 180,180,200);
                cy += contentH_;
            }
        }
    }
private:
    void recalcHeight() {
        int32_t h=0;
        for (auto& it : items_) { h += headerH_; if (it.expanded) h += contentH_; }
        setSize(width(), h);
    }
    std::vector<Item> items_;
    uint8_t hR_=38,hG_=38,hB_=55;
    uint8_t cR_=28,cG_=28,cB_=42;
    uint8_t txR_=220,txG_=220,txB_=220;
    int32_t headerH_ = 44, contentH_ = 80;
};
}
