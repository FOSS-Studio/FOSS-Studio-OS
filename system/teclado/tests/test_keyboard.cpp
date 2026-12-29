// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../../dds/msg.h"
#include "../../launcher/tests/check.h"
#include "../keyboard.h"

#include <vector>

static int find(const Keyboard& k, KeyKind kind, uint32_t cp = 0) {
    for (uint32_t i = 0; i < k.count(); i++)
        if (k.key(i).kind == kind && (kind != KeyKind::Char || k.key(i).cp == cp)) return int(i);
    return -1;
}
static uint32_t tap(Keyboard& k, int i) {
    if (i < 0) return 0;
    const Key key = k.key(uint32_t(i));
    bool r = false;
    k.touch(0, kTouchDown, key.x + key.w / 2, key.y + key.h / 2, &r);
    return k.touch(0, kTouchUp, key.x + key.w / 2, key.y + key.h / 2, &r);
}

int main() {
    check("altura-em-pe", keyboard_height_for(480, 800) == 288);
    check("altura-deitado-limitada", keyboard_height_for(1280, 800) == 320);

    for (uint32_t w : {480u, 1280u, 333u}) {
        Keyboard k;
        const uint32_t h = keyboard_height_for(w, 800);
        k.resize(w, h);
        bool inside = true, apart = true;
        for (uint32_t i = 0; i < k.count(); i++) {
            const Key& a = k.key(i);
            inside = inside && a.x >= 0 && a.y >= 0 && a.w > 0 && a.x + a.w <= int(w) && a.y + a.h <= int(h);
            for (uint32_t j = i + 1; j < k.count(); j++) {
                const Key& b = k.key(j);
                apart = apart && !(a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h);
            }
        }
        check("teclas-dentro-da-janela", inside);
        check("teclas-sem-sobreposicao", apart);
    }

    Keyboard k;
    k.resize(480, 288);
    check("letra", tap(k, find(k, KeyKind::Char, 'q')) == 'q');
    check("cedilha", tap(k, find(k, KeyKind::Char, 0xE7)) == 0xE7);
    check("shift-nao-digita", tap(k, find(k, KeyKind::Shift)) == 0 && k.shift());
    check("shift-vale-uma-letra", tap(k, find(k, KeyKind::Char, 0xE7)) == 0xC7 && !k.shift() && tap(k, find(k, KeyKind::Char, 'a')) == 'a');
    check("apagar-enter-espaco", tap(k, find(k, KeyKind::Backspace)) == kTextBackspace && tap(k, find(k, KeyKind::Enter)) == kTextEnter &&
                                     tap(k, find(k, KeyKind::Space)) == ' ');
    check("pagina-de-numeros", tap(k, find(k, KeyKind::Page)) == 0 && k.symbols() && tap(k, find(k, KeyKind::Char, '7')) == '7');
    tap(k, find(k, KeyKind::Page));
    check("volta-as-letras", !k.symbols() && find(k, KeyKind::Char, 'q') >= 0);

    const Key q = k.key(uint32_t(find(k, KeyKind::Char, 'q')));
    bool r = false;
    k.touch(1, kTouchDown, q.x + 1, q.y + 1, &r);
    check("soltar-fora-nao-digita", k.touch(1, kTouchUp, 470, 280, &r) == 0);
    k.touch(1, kTouchDown, q.x + 1, q.y + 1, &r);
    check("cancel-nao-digita", k.touch(1, kTouchCancel, q.x + 1, q.y + 1, &r) == 0);
    check("dedo-invalido-ignorado", k.touch(99, kTouchDown, 1, 1, &r) == 0 && !r);

    Font font;
    check("fonte-do-sistema", font.load("../fonts/DejaVuSans.ttf"));
    std::vector<uint8_t> px(480 * 4 * 288, 0);
    k.draw(Surface{px.data(), 480 * 4, 480, 288}, font);
    bool opaque = true;
    for (size_t i = 3; i < px.size(); i += 4) opaque = opaque && px[i] == 0xFF;
    check("desenho-opaco", opaque);
    return done();
}
