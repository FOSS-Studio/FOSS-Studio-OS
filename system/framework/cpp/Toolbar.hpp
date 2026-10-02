// Toolbar.hpp - ported from Toolbar.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class Toolbar : public View {
public:
    Toolbar() { setBackgroundColor(0xFF1C2D64); setSize(0,56); } // Paint.rgb(28,45,100)
    void setTitle(const std::string& t) { title_ = t; }
    void setSubtitle(const std::string& s) { subtitle_ = s; }
    void setShowBack(bool b) { showBack_ = b; }
    void addAction(const std::string& icon) { actionIcons_.push_back(icon); }

    using ClickCallback = void(*)(void*);
    void setOnBackClickCallback(ClickCallback cb, void* ctx) { onBackFn_=cb; onBackCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t) override {
        if (showBack_ && localX < 48) { if (onBackFn_) onBackFn_(onBackCtx_); }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        canvas.fillRect(absX, absY+height(), width(), 3, 0,0,0,60);
        int32_t tx = absX+16;
        if (showBack_) { canvas.drawText("\xE2\x86\x90", absX+8, absY+36, 22.0f, icR_,icG_,icB_); tx = absX+48; }
        canvas.drawText(title_, tx, absY+(subtitle_.empty()?36:26), 18.0f, ttR_,ttG_,ttB_);
        if (!subtitle_.empty()) canvas.drawText(subtitle_, tx, absY+44, 12.0f, stR_,stG_,stB_);
        int32_t ax = absX+width()-8;
        for (int32_t i=(int32_t)actionIcons_.size()-1;i>=0;i--) {
            ax -= 40;
            canvas.drawText(actionIcons_[i], ax, absY+36, 20.0f, icR_,icG_,icB_);
        }
    }
private:
    std::string title_, subtitle_;
    bool showBack_ = false;
    std::vector<std::string> actionIcons_;
    uint8_t ttR_=255,ttG_=255,ttB_=255;
    uint8_t stR_=180,stG_=200,stB_=220;
    uint8_t icR_=255,icG_=255,icB_=255;
    ClickCallback onBackFn_=nullptr; void* onBackCtx_=nullptr;
};
}
