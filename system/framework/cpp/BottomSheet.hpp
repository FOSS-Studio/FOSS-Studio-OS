// BottomSheet.hpp - ported from BottomSheet.java. Same hardcoded
// screen-width overlay note as AlertDialog (matches original).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class BottomSheet : public View {
public:
    BottomSheet() { setBackgroundColor(0xFF1C1C28); } // Paint.rgb(28,28,40)
    void setTitle(const std::string& t) { title_ = t; }
    void addItem(const std::string& item) { items_.push_back(item); setSize(width(), 80+(int32_t)items_.size()*itemHeight_); }
    void show() { sheetVisible_ = true; }
    void dismiss() { sheetVisible_ = false; }
    bool isSheetVisible() const { return sheetVisible_; }
    int32_t getClickedIndex() const { return clickedIndex_; }

    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        if (localY < 64) return;
        int32_t idx = (localY - 64) / itemHeight_;
        if (idx >= 0 && idx < (int32_t)items_.size()) {
            clickedIndex_ = idx;
            if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
        }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        if (!sheetVisible_) return;
        canvas.fillRect(0, 0, 480, absY, 0,0,0,140);
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 20, br,bg,bb,ba);
        canvas.fillRoundRect(absX+width()/2-20, absY+10, 40, 4, 2, 80,80,100,255);
        if (!title_.empty()) canvas.drawText(title_, absX+20, absY+46, 16.0f, 255,255,255);
        for (int32_t i=0;i<(int32_t)items_.size();i++) {
            int32_t iy = absY+64+i*itemHeight_;
            canvas.fillRect(absX, iy-1, width(), 1, 40,40,55,255);
            canvas.drawText(items_[i], absX+20, iy+(int32_t)(itemHeight_/2.0f+5.0f), 15.0f, 220,220,220);
        }
    }
private:
    std::string title_;
    std::vector<std::string> items_;
    int32_t itemHeight_ = 52;
    bool sheetVisible_ = false;
    int32_t clickedIndex_ = -1;
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
