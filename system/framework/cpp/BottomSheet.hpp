// BottomSheet.hpp - ported from BottomSheet.java. Same hardcoded
// screen-width overlay note as AlertDialog (matches original).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class BottomSheet : public View {
public:
    BottomSheet() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(28,28,40)
    void setTitle(const std::string& t) { title_ = t; }
    void addItem(const std::string& item) { items_.push_back(item); setSize(width(), pt(80)+(int32_t)items_.size()*itemHeight_); }
    void show() { sheetVisible_ = true; }
    void dismiss() { sheetVisible_ = false; }
    bool isSheetVisible() const { return sheetVisible_; }
    int32_t getClickedIndex() const { return clickedIndex_; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        if (localY < pt(64)) return;
        int32_t idx = (localY - pt(64)) / itemHeight_;
        if (idx >= 0 && idx < (int32_t)items_.size()) {
            clickedIndex_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        if (!sheetVisible_) return;
        canvas.fillRect(0, 0, canvas.width(), absY, 0,0,0,100);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kCardRadius), br,bg,bb,ba);
        fill(canvas, absX+width()/2-pt(18), absY+pt(8), pt(36), pt(5), pt(3), theme::kSeparator);
        if (!title_.empty()) textCenter(canvas, title_, absX, absY+pt(24), width(), pt(28), float(pt(17)), theme::kText);
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t iy = absY+pt(64)+i*itemHeight_;
            canvas.fillRect(absX, iy-1, width(), 1, 198,198,200,255);
            textAt(canvas, items_[i], absX+pt(20), iy, itemHeight_, float(pt(17)), theme::kText);
        }
    }
private:
    std::string title_;
    std::vector<std::string> items_;
    int32_t itemHeight_ = pt(52);
    bool sheetVisible_ = false;
    int32_t clickedIndex_ = -1;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
