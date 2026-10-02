// ViewPager.hpp - ported from ViewPager.java. Swipe/drag paging isn't
// wired (no drag events in our click-only model) - nextPage()/
// prevPage() work via API; onClick cycles pages as a click-friendly
// substitute for swipe.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ViewPager : public View {
public:
    ViewPager() { setBackgroundColor(0xFF191923); } // Paint.rgb(25,25,35)
    void addPage(const std::string& title) { pageTitles_.push_back(title); }
    int32_t getCurrentPage() const { return currentPage_; }
    void setPage(int32_t p) { if (p>=0 && p<(int32_t)pageTitles_.size()) currentPage_=p; }
    void nextPage() { if (currentPage_<(int32_t)pageTitles_.size()-1) { currentPage_++; if(onChangedFn_) onChangedFn_(onChangedCtx_); } }
    void prevPage() { if (currentPage_>0) { currentPage_--; if(onChangedFn_) onChangedFn_(onChangedCtx_); } }

    using ChangeCallback = void(*)(void*);
    void setOnPageChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    // Tap right half = next page, left half = previous - a click-based
    // stand-in for the swipe gesture the original relied on.
    void onClickAt(int32_t localX, int32_t) override {
        if (localX > width()/2) nextPage(); else prevPage();
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        canvas.fillRect(absX, absY, width(), height()-30, 35,35,48,255);
        if (!pageTitles_.empty()) {
            std::string title = "Pagina: " + pageTitles_[currentPage_];
            canvas.drawText(title, absX+20, absY+height()/2, 16.0f, txR_,txG_,txB_);
        }
        if (!pageTitles_.empty()) {
            int32_t total=(int32_t)pageTitles_.size(), spacing=16;
            int32_t startX = absX+width()/2-(total*spacing)/2;
            for (int32_t i=0;i<total;i++) {
                bool active = (i==currentPage_);
                canvas.fillCircle(startX+i*spacing, absY+height()-12, active?5:3, active?indR_:inR_, active?indG_:inG_, active?indB_:inB_, 255);
            }
        }
    }
private:
    std::vector<std::string> pageTitles_;
    int32_t currentPage_ = 0;
    uint8_t indR_=80,indG_=140,indB_=255;
    uint8_t inR_=60,inG_=60,inB_=80;
    uint8_t txR_=220,txG_=220,txB_=220;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
