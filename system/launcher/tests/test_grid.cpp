// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../grid.h"
#include "check.h"

int main() {
    {
        const GridLayout g = grid_layout(0, 800, 5);
        check("largura-0-grade-vazia", g.cols == 0 && grid_hit(g, 0, 0, 0) == -1);
        int32_t a, b, c, d;
        check("grade-vazia-sem-celula", !grid_cell_rect(g, 0, 0, &a, &b, &c, &d));
        check("altura-negativa-vazia", grid_layout(100, -1, 5).cols == 0);
        check("sem-apps-vazia", grid_layout(1280, 800, 0).cols == 0);
        check("tamanho-absurdo-vazio", grid_layout(100000, 800, 5).cols == 0 && grid_layout(800, 100000, 5).cols == 0);
    }
    {
        const GridLayout g = grid_layout(1280, 800, 10);
        check("colunas-8-no-limite", g.cols == 8 && g.cell_w == 160 && g.rows == 2);
        check("celula-mais-alta", g.cell_h == 184);
        check("topo-entre-24-e-96", g.top == 66);
        check("cabe-sem-rolar", g.content_h == 66 + 2 * 184 && g.max_scroll == 0);
        int32_t x, y, w, h;
        check("celula-0", grid_cell_rect(g, 0, 0, &x, &y, &w, &h) && x == 0 && y == 66 && w == 160 && h == 184);
        check("celula-9-segunda-linha", grid_cell_rect(g, 9, 0, &x, &y, &w, &h) && x == 160 && y == 66 + 184);
        check("celula-10-nao-existe", !grid_cell_rect(g, 10, 0, &x, &y, &w, &h));
        check("acerto-celula-0", grid_hit(g, 5, 70, 0) == 0);
        check("acerto-ultimo-pixel-da-celula-0", grid_hit(g, 159, 249, 0) == 0 && grid_hit(g, 160, 249, 0) == 1 && grid_hit(g, 159, 250, 0) == 8);
        check("acerto-na-folga-de-cima", grid_hit(g, 5, 65, 0) == -1 && grid_hit(g, 5, 66, 0) == 0);
        check("acerto-depois-do-ultimo-vazio", grid_hit(g, 400, 66 + 184 + 5, 0) == -1 && grid_hit(g, 320, 66 + 184 + 5, 0) == -1 && grid_hit(g, 160, 66 + 184 + 5, 0) == 9);
        check("acerto-fora-da-tela", grid_hit(g, -1, 100, 0) == -1 && grid_hit(g, 1280, 100, 0) == -1 && grid_hit(g, 5, -1, 0) == -1 && grid_hit(g, 5, 800, 0) == -1);
    }
    {
        const GridLayout g = grid_layout(720, 1280, 30);  // celular: 4 colunas
        check("celular-4-colunas", g.cols == 4 && g.cell_w == 180 && g.rows == 8);
        check("rola", g.max_scroll > 0 && g.content_h == g.top + 8 * g.cell_h && g.max_scroll == g.content_h - 1280);
        check("clamp-negativo", grid_clamp_scroll(g, -50) == 0);
        check("clamp-alto", grid_clamp_scroll(g, 1 << 30) == g.max_scroll);
        check("clamp-dentro", grid_clamp_scroll(g, 10) == 10);
        int32_t x, y, w, h;
        grid_cell_rect(g, 4, 100, &x, &y, &w, &h);
        check("rolagem-sobe-a-celula", y == g.top + g.cell_h - 100);
        check("acerto-com-rolagem", grid_hit(g, 5, g.top + g.cell_h - 100 + 3, 100) == 4);
        check("acerto-com-rolagem-na-ultima-linha", grid_hit(g, 5, 1279, g.max_scroll) >= 0);
        const int32_t ly = g.top + 7 * g.cell_h + 2 - g.max_scroll;  // dentro da ultima linha (8a)
        check("ultima-celula-e-a-29", grid_hit(g, 185, ly, g.max_scroll) == 29 && grid_hit(g, 5, ly, g.max_scroll) == 28);
        check("depois-da-ultima-vazio", grid_hit(g, 2 * 180 + 5, ly, g.max_scroll) == -1);
    }
    {
        const GridLayout g = grid_layout(100, 100, 3);  // estreita: uma coluna so
        check("uma-coluna", g.cols == 1 && g.cell_w == 100 && g.rows == 3 && g.top == 24);
        const GridLayout t = grid_layout(1, 1, 2);
        check("janela-de-1-pixel-nao-quebra", t.cols == 1 && t.cell_w == 1 && t.cell_h >= 1 && grid_hit(t, 0, 0, 0) == -1);  // a janela so tem 1 px, na folga de cima
        const GridLayout m = grid_layout(16384, 16384, 0xFFFFFFFFu);  // contagem absurda: sem estouro
        check("contagem-enorme-sem-estouro", m.cols == 8 && m.content_h > 0 && m.max_scroll >= 0);
        int32_t x, y, w, h;
        check("celula-enorme-sem-estouro", grid_cell_rect(m, 0xFFFFFFFEu, 0, &x, &y, &w, &h));
        check("acerto-no-fim-enorme", grid_hit(m, 5, 5, 2000000000) >= 0);
    }
    return done();
}
