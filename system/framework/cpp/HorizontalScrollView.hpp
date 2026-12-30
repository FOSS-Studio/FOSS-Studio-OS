// HorizontalScrollView.hpp - ported from HorizontalScrollView.java.
// Same childOffsetX approach as ScrollView, horizontal axis. Same
// no-clipping caveat applies (matches the original).
#pragma once
#include <cstdint>
#include <algorithm>
#include "Theme.hpp"
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class HorizontalScrollView : public View {
public:
    HorizontalScrollView() = default;
    void scrollTo(int32_t x) { scrollX_ = std::clamp(x, 0, maxScroll()); }
    int32_t getScrollX() const { return scrollX_; }
    void noteChildBounds(int32_t childX, int32_t childWidth) {
        noted_ = std::max(noted_, childX + childWidth);
    }
    bool canScroll(bool vertical) const override { return !vertical && maxScroll() > 0; }
    bool scrollBy(int32_t dx, int32_t) override {
        const int32_t before = scrollX_;
        scrollTo(scrollX_ + dx);
        return scrollX_ != before;
    }
protected:
    int32_t childOffsetX() const override { return -scrollX_; }
    bool clipsChildren() const override { return true; }
private:
    int32_t maxScroll() const {
        int32_t w = noted_;
        for (const View* c : children()) if (c->isVisible()) w = std::max(w, c->x() + c->width());
        return std::max(0, w - width());
    }
    int32_t noted_ = 0;
    int32_t scrollX_ = 0;
};
}
