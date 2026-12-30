// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O canvas sai em BGRA pre-multiplicado, o formato do DDS.
#include "../Canvas.hpp"
#include "../ListView.hpp"
#include "../ScrollView.hpp"
#include "../EditText.hpp"
#include "../../../launcher/tests/check.h"

#include <string.h>

using rootos::Canvas;

static bool px(Canvas& c, int x, int y, int b, int g, int r, int a) {
    int32_t n = 0;
    const unsigned char* p = c.rawPixels(&n) + (y * c.width() + x) * 4;
    return p[0] == b && p[1] == g && p[2] == r && p[3] == a;
}

int main() {
    Canvas c(40, 40);
    check("comeca-transparente", px(c, 0, 0, 0, 0, 0, 0));
    c.fillRect(0, 0, 10, 10, 200, 100, 50, 255);
    check("opaco-em-ordem-bgra", px(c, 5, 5, 50, 100, 200, 255));
    c.fillRect(10, 0, 10, 10, 200, 100, 50, 128);
    check("meio-alpha-pre-multiplicado", px(c, 15, 5, 25, 50, 100, 128));
    c.fillRect(10, 0, 10, 10, 0, 0, 0, 128);
    check("alpha-acumula", px(c, 15, 5, 12, 25, 50, 192));
    c.fillRect(0, 0, 10, 10, 255, 255, 255, 0);
    check("alpha-zero-nao-pinta", px(c, 5, 5, 50, 100, 200, 255));
    c.fillRoundRect(0, 20, 20, 20, 6, 10, 20, 30, 255);
    check("arredondado", px(c, 10, 30, 30, 20, 10, 255) && px(c, 0, 20, 0, 0, 0, 0));
    c.strokeRoundRect(20, 0, 20, 20, 0, 2, 10, 20, 30, 255);
    check("contorno", px(c, 20, 10, 30, 20, 10, 255) && px(c, 30, 10, 0, 0, 0, 0));
    c.fillCircle(30, 30, 5, 10, 20, 30, 255);
    check("circulo", px(c, 30, 30, 30, 20, 10, 255));
    // lista com titulo: tocar no titulo nao escolhe linha
    rootos::ListView list;
    list.setSize(100, 200);
    list.setHeader("S");
    list.addItem("a");
    list.addItem("b");
    list.onClickAt(5, 5);
    check("titulo-nao-escolhe", list.getSelected() == -1);
    list.onClickAt(5, list.headerHeight() + 50);
    check("segunda-linha", list.getSelected() == 1);
    // rolagem: para nas pontas, e o toque acha a linha que esta na tela
    check("lista-nao-rola-se-cabe", !list.canScroll(true));
    for (int i = 0; i < 20; i++) list.addItem("x");
    check("lista-rola", list.canScroll(true) && list.scrollBy(0, 44));
    list.onClickAt(5, list.headerHeight() + 1);
    check("linha-rolada", list.getSelected() == 1);
    rootos::ScrollView sv;
    sv.setSize(50, 100);
    rootos::View child;
    child.setSize(50, 300);
    sv.addChild(&child);
    check("mede-pelos-filhos", sv.canScroll(true));
    sv.scrollBy(0, 1000);
    check("para-no-fim", sv.getScrollY() == 200);
    sv.scrollBy(0, -1000);
    check("para-no-comeco", sv.getScrollY() == 0 && !sv.scrollBy(0, -1));
    sv.removeChild(&child);
    // digitacao em UTF-8: apagar tira o caractere inteiro
    rootos::EditText field;
    for (uint32_t cp : {0x6Fu, 0x6Cu, 0xE1u}) field.typeText(cp);
    check("digita-acento", field.getText() == "ol\xC3\xA1");
    field.typeText(8);
    check("apaga-inteiro", field.getText() == "ol");
    for (int i = 0; i < 5; i++) field.typeText(8);
    check("apagar-vazio", field.getText().empty());
    return done();
}
