// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../../dds/msg.h"
#include "../../launcher/tests/check.h"
#include "../bar.h"

static NavButton tap(Bar& b, int x, int y) {
    bool r = false;
    b.touch(0, kTouchDown, x, y, &r);
    return b.touch(0, kTouchUp, x, y, &r);
}

int main() {
    Bar b;
    b.resize(480, 50);
    check("voltar-a-esquerda", tap(b, 100, 25) == NavButton::Back);
    check("inicio-a-direita", tap(b, 400, 25) == NavButton::Home);
    check("fora-da-barra", tap(b, 100, 60) == NavButton::None);
    bool r = false;
    b.touch(0, kTouchDown, 100, 25, &r);
    check("soltar-no-outro-nao-vale", b.touch(0, kTouchUp, 400, 25, &r) == NavButton::None);
    b.touch(0, kTouchDown, 100, 25, &r);
    check("cancel-nao-vale", b.touch(0, kTouchCancel, 100, 25, &r) == NavButton::None);
    check("dedo-invalido", b.touch(99, kTouchDown, 1, 1, &r) == NavButton::None && !r);
    return done();
}
