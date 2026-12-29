// ViewPager.hpp - ported from ViewPager.java. Swipe/drag paging isn't
// wired (no drag events in our click-only model) - nextPage()/
// prevPage() work via API; onClick cycles pages as a click-friendly
// substitute for swipe.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class ViewPager : public View {
public:
    ViewPager() { setBackgroundColor(0xFFF2F2F7); } // Paint.rgb(25,25,35)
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
        canvas.fillRect(absX, absY, width(), height()-pt(30), 255,255,255,255);
        if (!pageTitles_.empty()) {
            const std::string& title = pageTitles_[currentPage_];
            textCenter(canvas, title, absX, absY, width(), height()-pt(30), float(pt(17)), {txR_,txG_,txB_});
        }
        if (!pageTitles_.empty()) {
            int32_t total=(int32_t)pageTitles_.size(), spacing=pt(16);
            int32_t startX = absX+width()/2-(total*spacing)/2;
            for (int32_t i=0;i<total;i++) {
                bool active = (i==currentPage_);
                canvas.fillCircle(startX+i*spacing, absY+height()-pt(14), pt(4), active?indR_:inR_, active?indG_:inG_, active?indB_:inB_, 255);
            }
        }
    }
private:
    std::vector<std::string> pageTitles_;
    int32_t currentPage_ = 0;
    uint8_t indR_=0,indG_=0,indB_=0;
    uint8_t inR_=198,inG_=198,inB_=200;
    uint8_t txR_=0,txG_=0,txB_=0;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
