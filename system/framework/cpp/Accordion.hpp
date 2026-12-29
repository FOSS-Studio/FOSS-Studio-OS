// Accordion.hpp - ported from Accordion.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class Accordion : public View {
public:
    struct Item { std::string title, content; bool expanded=false; };
    Accordion() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(28,28,40)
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
            textAt(canvas, label, absX+pt(16), cy, headerH_, float(pt(17)), {txR_,txG_,txB_});
            canvas.fillRect(absX, cy+headerH_-1, width(), 1, 198,198,200,255);
            cy += headerH_;
            if (it.expanded) {
                canvas.fillRect(absX, cy, width(), contentH_, cR_,cG_,cB_,255);
                textAt(canvas, it.content, absX+pt(16), cy, contentH_, float(pt(15)), theme::kSecondary);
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
    uint8_t hR_=255,hG_=255,hB_=255;
    uint8_t cR_=242,cG_=242,cB_=247;
    uint8_t txR_=0,txG_=0,txB_=0;
    int32_t headerH_ = pt(theme::kRow), contentH_ = pt(80);
};
}
