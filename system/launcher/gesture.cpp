// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "gesture.h"

namespace {
int64_t iabs(int64_t v) { return v < 0 ? -v : v; }
}

Gesture TouchTracker::feed(uint32_t id, uint32_t phase, int32_t x, int32_t y) {
    Gesture g;
    if (phase == 0) {  // down
        if (active_) return g;  // segundo dedo: ignorado (se o primeiro sumiu sem UP, o CANCEL do DDS limpa)
        active_ = true;
        drag_ = false;
        id_ = id;
        x0_ = x;
        y0_ = last_y_ = y;
        return g;
    }
    if (!active_ || id != id_) return g;
    if (phase == 1) {  // move
        if (!drag_ && (iabs(int64_t(x) - x0_) > kTouchSlop || iabs(int64_t(y) - y0_) > kTouchSlop)) {
            drag_ = true;
            last_y_ = y0_;  // a rolagem comeca de onde o dedo desceu, sem salto
        }
        if (drag_) {
            g.kind = Gesture::Scroll;
            g.dy = int32_t(int64_t(last_y_) - y);
            last_y_ = y;
            if (g.dy == 0) g.kind = Gesture::None;
        }
        return g;
    }
    const bool was_drag = drag_;
    active_ = drag_ = false;
    if (phase == 2 && !was_drag) {
        g.kind = Gesture::Tap;
        g.x = x;
        g.y = y;
    }
    return g;  // cancel (3) e qualquer outro fase: so solta
}
