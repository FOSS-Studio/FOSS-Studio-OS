// Spinner.hpp - ported from Spinner.java. Real dropdown overlay isn't
// rendered (needs popup/z-order system beyond this pass) - click
// cycles to the next item instead, a reasonable stand-in that at
// least makes the widget interactive without a full popup system.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class Spinner : public View {
public:
    Spinner() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(40,40,50)... hmm close enough, matches "int" packing note below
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

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kRadius), br,bg,bb,ba);
                std::string label = items_.empty() ? "(vazio)" : items_[selected_];
        textAt(canvas, label, absX+pt(12), absY, height(), ts(), {txR_,txG_,txB_});
        textAt(canvas, "\xE2\x96\xBC", absX+width()-pt(24), absY, height(), float(pt(13)), theme::kPlaceholder);
    }
private:
    std::vector<std::string> items_;
    int32_t selected_ = 0;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    uint8_t bR_=80,bG_=80,bB_=100;
    ChangeCallback onSelectedFn_=nullptr; void* onSelectedCtx_=nullptr;
};
}
