// HorizontalScrollView.hpp - ported from HorizontalScrollView.java.
// Same childOffsetX approach as ScrollView, horizontal axis. Same
// no-clipping caveat applies (matches the original).
#pragma once
#include <cstdint>
#include <algorithm>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class HorizontalScrollView : public View {
public:
    HorizontalScrollView() = default;
    void scrollTo(int32_t x) {
        int32_t maxScroll = contentWidth_ - width();
        if (maxScroll < 0) maxScroll = 0;
        scrollX_ = x < 0 ? 0 : (x > maxScroll ? maxScroll : x);
    }
    int32_t getScrollX() const { return scrollX_; }
    void noteChildBounds(int32_t childX, int32_t childWidth) {
        contentWidth_ = std::max(contentWidth_, childX + childWidth);
    }
protected:
    int32_t childOffsetX() const override { return -scrollX_; }
private:
    int32_t contentWidth_ = 0;
    int32_t scrollX_ = 0;
};
}
