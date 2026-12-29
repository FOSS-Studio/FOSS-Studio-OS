// RatingBar.hpp - ported from RatingBar.java. Stars rendered as the
// "★" text glyph (works now that canvas_draw_text decodes UTF-8).
#pragma once
#include <cstdint>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class RatingBar : public View {
public:
    RatingBar() = default;
    void setRating(float r) { rating_ = r < 0 ? 0 : (r > stars_ ? stars_ : r); }
    float getRating() const { return rating_; }
    void setStars(int32_t s) { stars_ = s; }
    void setStarColor(uint8_t r,uint8_t g,uint8_t b) { sR_=r;sG_=g;sB_=b; }
    void setEmptyColor(uint8_t r,uint8_t g,uint8_t b) { eR_=r;eG_=g;eB_=b; }
    void setStarSize(int32_t s) { starSize_ = s; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }
    void onClickAt(int32_t localX, int32_t) override {
        int32_t idx = localX / (star() + 4);
        setRating((float)(idx + 1));
        if (onChangedFn_) onChangedFn_(onChangedCtx_);
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        for (int32_t i = 0; i < stars_; i++) {
            bool filled = i < (int32_t)rating_;
            canvas.drawText("\xE2\x98\x85", absX + i*(star()+4), absY + (height() - star())/2,
                             (float)star(), filled?sR_:eR_, filled?sG_:eG_, filled?sB_:eB_);
        }
    }
private:
    int32_t stars_ = 5; float rating_ = 0;
    uint8_t sR_=255,sG_=149,sB_=0;
    uint8_t eR_=209,eG_=209,eB_=214;
    int32_t starSize_ = 0;
    int32_t star() const { return starSize_ > 0 ? starSize_ : pt(28); }
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
