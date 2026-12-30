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
#include "Theme.hpp"
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ScrollView : public View {
public:
    ScrollView() { setBackgroundColor(0); }
    void scrollTo(int32_t y) { scrollY_ = std::clamp(y, 0, maxScroll()); }
    int32_t getScrollY() const { return scrollY_; }
    // Opcional: o conteudo tambem e medido pelos filhos visiveis.
    void noteChildBounds(int32_t childY, int32_t childHeight) {
        noted_ = std::max(noted_, childY + childHeight);
    }
    bool canScroll(bool vertical) const override { return vertical && maxScroll() > 0; }
    bool scrollBy(int32_t, int32_t dy) override {
        const int32_t before = scrollY_;
        scrollTo(scrollY_ + dy);
        return scrollY_ != before;
    }
protected:
    int32_t childOffsetY() const override { return -scrollY_; }
    bool clipsChildren() const override { return true; }
    void drawOverlay(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t content = contentHeight();
        if (content <= height()) return;
        const int32_t h = height()*height()/content, y = absY + scrollY_*height()/content;
        canvas.fillRoundRect(absX+width()-pt(5), y, pt(3), h, pt(2), 0,0,0,70);
    }
private:
    int32_t contentHeight() const {
        int32_t h = noted_;
        for (const View* c : children()) if (c->isVisible()) h = std::max(h, c->y() + c->height());
        return h;
    }
    int32_t maxScroll() const { return std::max(0, contentHeight() - height()); }
    int32_t noted_ = 0;
    int32_t scrollY_ = 0;
};
}
