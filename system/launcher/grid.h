// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A grade de apps do launcher: contas puras (sem tela, sem socket), para testar sozinhas.
#pragma once
#include <stdint.h>

struct GridLayout {
    int32_t w, h;          // a janela
    int32_t cols, rows;    // colunas e linhas (rows pode passar da tela: ai rola)
    int32_t cell_w, cell_h;
    int32_t top;           // folga de cima
    uint32_t count;
    int32_t content_h;     // altura de tudo (top + rows * cell_h)
    int32_t max_scroll;    // 0 se cabe
};

// Colunas pela largura (celulas de uns 150 px, de 1 a 8), celula 1,15 vezes mais alta que larga.
// w, h <= 0 ou count 0 dao uma grade vazia (cols 0).
GridLayout grid_layout(int32_t w, int32_t h, uint32_t count);
int32_t grid_clamp_scroll(const GridLayout& g, int32_t scroll);
// O retangulo da celula i, ja com a rolagem. false se i nao existe.
bool grid_cell_rect(const GridLayout& g, uint32_t i, int32_t scroll, int32_t* x, int32_t* y, int32_t* cw, int32_t* ch);
// A celula sob (x, y), ou -1 (fora da tela, na folga, no vazio depois da ultima).
int32_t grid_hit(const GridLayout& g, int32_t x, int32_t y, int32_t scroll);
