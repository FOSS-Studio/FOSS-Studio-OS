// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ajuste da tela do guest a uma janela de outro tamanho (mantem a proporcao, com bordas) e o caminho de
// volta do ponteiro. Sem X11, para testar.
#pragma once
#include <stdint.h>

struct Fit {
    uint32_t fw = 0, fh = 0;      // tela do guest
    uint32_t ww = 0, wh = 0;      // janela
    int32_t dx = 0, dy = 0;       // onde a tela cai na janela
    uint32_t dw = 0, dh = 0;      // e com que tamanho
};

Fit fit_make(uint32_t fw, uint32_t fh, uint32_t ww, uint32_t wh);
// Ponto da janela para a tela do guest, preso a tela (fora da area, vai para a borda mais perto).
void fit_to_guest(const Fit& f, int32_t wx, int32_t wy, int32_t* gx, int32_t* gy);

struct DRect {
    int32_t x0, y0, x1, y1;  // [x0,x1) x [y0,y1)
};
// Retangulo do guest para o da janela que o cobre (arredondando para fora), cortado a area da tela.
DRect fit_dest_rect(const Fit& f, uint32_t gx, uint32_t gy, uint32_t gw, uint32_t gh);

// Desenha o retangulo dr (da janela) em out (ow x oh, 4 bytes por pixel, ostride bytes por linha) pelo
// vizinho mais proximo. Fora de [dx, dx+dw) x [dy, dy+dh) pinta preto. Nada passa dos limites de out.
void fit_render(const Fit& f, const uint8_t* src, uint32_t sstride, uint8_t* out, uint32_t ostride, DRect dr);
