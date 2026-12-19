// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Desenho da tela inicial: fundo, a grade de apps (quadrado colorido com a inicial + nome), e o
// aviso de lista vazia. Sem estado: tudo vem dos argumentos, para testar so com memoria.
#pragma once
#include "applink.h"
#include "grid.h"
#include "surface.h"
#include "text.h"

// pressed: indice da celula sob o dedo (-1 nenhuma); font pode estar sem carregar (so os quadrados).
void draw_home(const Surface& s, Font& font, const AppEntry* apps, size_t n, const GridLayout& g, int32_t scroll, int32_t pressed);
// A cor do icone de um app (0xRRGGBB), estavel por uid.
uint32_t icon_color(uint32_t uid);
// Retangulo arredondado com borda suave, cor 0xRRGGBB e alpha 0..255, cortado na superficie.
void fill_round_rect(const Surface& s, int x, int y, int w, int h, int r, uint32_t rgb, uint32_t alpha);
