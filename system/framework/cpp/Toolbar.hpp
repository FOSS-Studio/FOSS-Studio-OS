// Toolbar.hpp - ported from Toolbar.java.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class Toolbar : public View {
public:
    Toolbar() { setBackgroundColor(0xFFF9F9F9); setSize(0,pt(theme::kRow)); } // Paint.rgb(28,45,100)
    void setTitle(const std::string& t) { title_ = t; }
    void setSubtitle(const std::string& s) { subtitle_ = s; }
    void setShowBack(bool b) { showBack_ = b; }
    void addAction(const std::string& icon) { actionIcons_.push_back(icon); }

    using ClickCallback = void(*)(void*);
    void setOnBackClickCallback(ClickCallback cb, void* ctx) { onBackFn_=cb; onBackCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t) override {
        if (showBack_ && localX < pt(theme::kRow)) { if (onBackFn_) onBackFn_(onBackCtx_); }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        canvas.fillRect(absX, absY+height()-1, width(), 1, 198,198,200,255);
        const int32_t side = pt(theme::kRow), h = height();
        if (showBack_) textCenter(canvas, "\xE2\x80\xB9", absX, absY, side, h, float(pt(30)), {icR_,icG_,icB_});
        if (subtitle_.empty()) {
            textCenter(canvas, title_, absX, absY, width(), h, float(pt(17)), {ttR_,ttG_,ttB_});
        } else {
            textCenter(canvas, title_, absX, absY, width(), h*3/5, float(pt(17)), {ttR_,ttG_,ttB_});
            textCenter(canvas, subtitle_, absX, absY+h*3/5, width(), h*2/5, float(pt(12)), {stR_,stG_,stB_});
        }
        int32_t ax = absX+width()-pt(4);
        for (int32_t i=(int32_t)actionIcons_.size()-1;i>=0;i--) {
            ax -= side;
            textCenter(canvas, actionIcons_[i], ax, absY, side, h, float(pt(20)), {icR_,icG_,icB_});
        }
    }
private:
    std::string title_, subtitle_;
    bool showBack_ = false;
    std::vector<std::string> actionIcons_;
    uint8_t ttR_=0,ttG_=0,ttB_=0;
    uint8_t stR_=110,stG_=110,stB_=115;
    uint8_t icR_=0,icG_=122,icB_=255;
    ClickCallback onBackFn_=nullptr; void* onBackCtx_=nullptr;
};
}
