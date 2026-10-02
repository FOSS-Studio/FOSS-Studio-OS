// LinearLayout.hpp - ported from LinearLayout.java. Children stacking
// logic is the only real content here (child list itself comes from
// View base). Coordinate note: the original sets each child's
// position using ITS OWN absolute x/y as the base
// (v.setPosition(x+cur, y+padding)) because that Java code's View
// uses absolute-in-window coordinates. Our View uses parent-relative
// coordinates instead (see the earlier architecture discussion), so
// children are positioned relative to THIS LinearLayout (starting at
// (padding,padding), not (this->x+padding, this->y+padding)) - same
// stacking behavior, adapted to the different coordinate model.
#pragma once
#include <cstdint>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class LinearLayout : public View {
public:
    LinearLayout() { setBackgroundColor(0); }
    void setHorizontal(bool h) { horizontal_ = h; relayout(); }
    void setGap(int32_t g) { gap_ = g; relayout(); }
    void setPadding(int32_t p) { padding_ = p; relayout(); }

    // Call after adding children (view_add_child) to (re)stack them.
    void relayout() {
        int32_t cur = padding_;
        for (View* v : children()) {
            if (horizontal_) { v->setPosition(cur, padding_); cur += v->width() + gap_; }
            else             { v->setPosition(padding_, cur); cur += v->height() + gap_; }
        }
    }
private:
    bool horizontal_ = false;
    int32_t gap_ = 0, padding_ = 0;
};
}
