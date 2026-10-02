// Spinner.hpp - ported from Spinner.java. Real dropdown overlay isn't
// rendered (needs popup/z-order system beyond this pass) - click
// cycles to the next item instead, a reasonable stand-in that at
// least makes the widget interactive without a full popup system.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class Spinner : public View {
public:
    Spinner() { setBackgroundColor(0xFF28283C); } // Paint.rgb(40,40,50)... hmm close enough, matches "int" packing note below
    void addItem(const std::string& item) { items_.push_back(item); }
    void setSelected(int32_t i) { if (i>=0 && i<(int32_t)items_.size()) selected_=i; }
    int32_t getSelected() const { return selected_; }
    std::string getSelectedItem() const { return items_.empty()?"":items_[selected_]; }

    using ChangeCallback = void(*)(void*);
    void setOnSelectedCallback(ChangeCallback cb, void* ctx) { onSelectedFn_=cb; onSelectedCtx_=ctx; }

    void onClick() override {
        if (!items_.empty()) selected_ = (selected_ + 1) % (int32_t)items_.size();
        if (onSelectedFn_) onSelectedFn_(onSelectedCtx_);
        View::onClick();
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 8, br,bg,bb,ba);
        canvas.strokeRoundRect(absX, absY, width(), height(), 8, 1, bR_,bG_,bB_,255);
        std::string label = items_.empty() ? "(vazio)" : items_[selected_];
        canvas.drawText(label, absX+10, absY+(int32_t)(height()/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
        canvas.drawText("\xE2\x96\xBC", absX+width()-22, absY+(int32_t)(height()/2.0f+5.0f), 14.0f, 160,160,160);
    }
private:
    std::vector<std::string> items_;
    int32_t selected_ = 0;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 15.0f;
    uint8_t bR_=80,bG_=80,bB_=100;
    ChangeCallback onSelectedFn_=nullptr; void* onSelectedCtx_=nullptr;
};
}
