// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Toque -> gesto: o primeiro dedo vale, os outros sao ignorados. Soltar sem ter andado mais que
// kTouchSlop e um TOQUE; andar mais que isso vira ARRASTE (rolagem) e o toque nao acontece.
#pragma once
#include <stdint.h>

constexpr int32_t kTouchSlop = 16;  // px [?: Android usa dp; aqui ainda e fixo]

struct Gesture {
    enum Kind { None, Tap, Scroll } kind = None;
    int32_t x = 0, y = 0;  // Tap: onde soltou
    int32_t dy = 0;        // Scroll: quanto o conteudo deve subir (dedo para cima = positivo)
};

class TouchTracker {
public:
    // phase: 0 down, 1 move, 2 up, 3 cancel (TouchPhase do DDS). Devolve o gesto que esse evento completou.
    Gesture feed(uint32_t id, uint32_t phase, int32_t x, int32_t y);
    bool pressed() const { return active_; }
    bool dragging() const { return active_ && drag_; }
    int32_t press_x() const { return x0_; }
    int32_t press_y() const { return y0_; }

private:
    bool active_ = false, drag_ = false;
    uint32_t id_ = 0;
    int32_t x0_ = 0, y0_ = 0, last_y_ = 0;
};
