// ScrollView.hpp - ported from ScrollView.java. Uses the childOffsetY
// hook (see View.hpp) to actually shift children when scrolled - the
// original's own drawRelative() does the equivalent by passing
// wy-scrollY down manually to each child.
//
// NOTE: children are NOT clipped to this view's own bounds - content
// can visually extend past the scrollview's rect when scrolled. This
// matches the original (its drawRelative() never clips either), not
// a new limitation introduced here. Real clipping needs a canvas
// clip-rect feature that doesn't exist yet.
#pragma once
#include <cstdint>
#include <algorithm>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ScrollView : public View {
public:
    ScrollView() { setBackgroundColor(0); }
    void scrollTo(int32_t y) {
        int32_t maxScroll = contentHeight_ - height();
        if (maxScroll < 0) maxScroll = 0;
        scrollY_ = y < 0 ? 0 : (y > maxScroll ? maxScroll : y);
    }
    int32_t getScrollY() const { return scrollY_; }
    // Call after view_add_child to keep contentHeight_ accurate,
    // matching the original's addChild: contentHeight=max(contentHeight,v.y+v.height).
    void noteChildBounds(int32_t childY, int32_t childHeight) {
        contentHeight_ = std::max(contentHeight_, childY + childHeight);
    }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        if (contentHeight_ > height()) {
            int32_t sbh = (int32_t)((float)height()/contentHeight_*height());
            int32_t sby = absY + (int32_t)((float)scrollY_/contentHeight_*height());
            canvas.fillRect(absX+width()-4, sby, 4, sbh, 80,80,100,255);
        }
    }
protected:
    int32_t childOffsetY() const override { return -scrollY_; }
private:
    int32_t contentHeight_ = 0;
    int32_t scrollY_ = 0;
};
}
