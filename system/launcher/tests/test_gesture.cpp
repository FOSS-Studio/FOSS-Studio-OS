// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../gesture.h"
#include "check.h"

int main() {
    {
        TouchTracker t;
        Gesture g = t.feed(1, 0, 100, 200);
        check("down-nao-e-gesto", g.kind == Gesture::None && t.pressed() && !t.dragging());
        g = t.feed(1, 2, 102, 203);
        check("down-up-parado-e-toque", g.kind == Gesture::Tap && g.x == 102 && g.y == 203 && !t.pressed());
    }
    {
        TouchTracker t;
        t.feed(1, 0, 100, 200);
        Gesture g = t.feed(1, 1, 100 + kTouchSlop, 200);
        check("andar-ate-o-limite-ainda-nao-e-arraste", g.kind == Gesture::None && !t.dragging());
        g = t.feed(1, 2, 100 + kTouchSlop, 200);
        check("soltar-no-limite-e-toque", g.kind == Gesture::Tap);
    }
    {
        TouchTracker t;
        t.feed(1, 0, 100, 200);
        Gesture g = t.feed(1, 1, 100, 200 - kTouchSlop - 1);
        check("passou-do-limite-vira-arraste", g.kind == Gesture::Scroll && g.dy == kTouchSlop + 1 && t.dragging());
        g = t.feed(1, 1, 100, 200 - kTouchSlop - 11);
        check("arraste-segue-o-dedo", g.kind == Gesture::Scroll && g.dy == 10);
        g = t.feed(1, 1, 100, 200 - kTouchSlop - 11);
        check("sem-mudanca-sem-gesto", g.kind == Gesture::None);
        g = t.feed(1, 1, 100, 200 - kTouchSlop - 1);
        check("voltar-o-dedo-rola-para-o-outro-lado", g.kind == Gesture::Scroll && g.dy == -10);
        g = t.feed(1, 2, 100, 50);
        check("soltar-depois-de-arrastar-nao-e-toque", g.kind == Gesture::None && !t.pressed());
    }
    {
        TouchTracker t;
        t.feed(1, 0, 100, 200);
        Gesture g = t.feed(1, 1, 100 + 3 * kTouchSlop, 200);
        check("arraste-so-na-horizontal-nao-rola-mas-cancela-o-toque", g.kind == Gesture::None && t.dragging());
        g = t.feed(1, 2, 100 + 3 * kTouchSlop, 200);
        check("e-soltar-nao-e-toque", g.kind == Gesture::None);
    }
    {
        TouchTracker t;
        t.feed(1, 0, 10, 10);
        Gesture g = t.feed(1, 3, 10, 10);
        check("cancel-solta-sem-toque", g.kind == Gesture::None && !t.pressed());
        g = t.feed(1, 2, 10, 10);
        check("up-depois-do-cancel-e-ignorado", g.kind == Gesture::None);
    }
    {
        TouchTracker t;
        t.feed(1, 0, 10, 10);
        Gesture g = t.feed(2, 0, 300, 300);
        check("segundo-dedo-ignorado", g.kind == Gesture::None && t.press_x() == 10);
        g = t.feed(2, 2, 300, 300);
        check("up-do-segundo-dedo-ignorado", g.kind == Gesture::None && t.pressed());
        g = t.feed(2, 1, 300, 900);
        check("move-do-segundo-dedo-ignorado", g.kind == Gesture::None && !t.dragging());
        g = t.feed(1, 2, 11, 11);
        check("primeiro-dedo-ainda-vale", g.kind == Gesture::Tap && g.x == 11);
    }
    {
        TouchTracker t;
        Gesture g = t.feed(1, 1, 5, 5);
        check("move-sem-down-ignorado", g.kind == Gesture::None && !t.pressed());
        g = t.feed(1, 2, 5, 5);
        check("up-sem-down-ignorado", g.kind == Gesture::None);
        t.feed(1, 0, 5, 5);
        g = t.feed(1, 9, 5, 5);
        check("fase-desconhecida-solta-sem-toque", g.kind == Gesture::None && !t.pressed());
        t.feed(1, 0, 5, 5);
        t.feed(1, 2, 5, 5);
        t.feed(1, 0, 7, 7);
        g = t.feed(1, 2, 7, 7);
        check("depois-do-toque-vem-outro", g.kind == Gesture::Tap && g.x == 7);
    }
    {
        TouchTracker t;
        t.feed(1, 0, 0, 0);
        Gesture g = t.feed(1, 1, 0, INT32_MAX);
        check("coordenada-extrema-sem-estouro", g.kind == Gesture::Scroll && g.dy == -INT32_MAX);
        g = t.feed(1, 1, 0, INT32_MIN);
        check("coordenada-extrema-2-sem-estouro", g.kind == Gesture::Scroll);
    }
    return done();
}
