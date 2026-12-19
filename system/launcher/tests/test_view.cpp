// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../view.h"
#include "check.h"

#include <string.h>
#include <vector>

static uint32_t at(const std::vector<uint32_t>& b, int w, int x, int y) { return b[size_t(y) * w + x]; }

static AppEntry app(uint32_t uid, const char* name) {
    AppEntry a;
    memset(&a, 0, sizeof a);
    a.uid = uid;
    snprintf(a.name, sizeof a.name, "%s", name);
    return a;
}

int main() {
    Font font;
    check("fonte", font.load("../fonts/DejaVuSans.ttf"));
    const int W = 640, H = 480;
    {  // fundo
        std::vector<uint32_t> b(size_t(W) * H, 0);
        Surface s = {reinterpret_cast<uint8_t*>(b.data()), uint32_t(W * 4), uint32_t(W), uint32_t(H)};
        GridLayout g = grid_layout(W, H, 0);
        draw_home(s, font, nullptr, 0, g, 0, -1);
        bool opaque = true;
        for (uint32_t v : b) opaque = opaque && (v >> 24) == 255;
        check("fundo-opaco-em-todo-pixel", opaque);
        check("degrade-cima-mais-claro-que-baixo", (at(b, W, 0, 0) & 0xFF) > (at(b, W, 0, H - 1) & 0xFF));
        // lista vazia mostra o aviso: tem pixel mais claro que o fundo no meio
        bool msg = false;
        for (int x = 0; x < W; x++) msg = msg || ((at(b, W, x, H / 2 - 8) & 0xFF) > 0x60);
        check("lista-vazia-mostra-aviso", msg);
    }
    AppEntry apps[12];
    for (int i = 0; i < 12; i++) {
        char n[40];
        snprintf(n, sizeof n, "App numero %d com nome comprido", i);
        apps[i] = app(10000 + uint32_t(i), n);
    }
    {
        std::vector<uint32_t> b(size_t(W) * H, 0);
        Surface s = {reinterpret_cast<uint8_t*>(b.data()), uint32_t(W * 4), uint32_t(W), uint32_t(H)};
        const GridLayout g = grid_layout(W, H, 12);
        draw_home(s, font, apps, 12, g, 0, -1);
        int32_t x, y, cw, ch;
        grid_cell_rect(g, 0, 0, &x, &y, &cw, &ch);
        const uint32_t px = at(b, W, x + cw / 2, y + ch / 10 + 3);  // dentro do quadrado do icone, perto do topo
        const uint32_t want = icon_color(10000);
        check("icone-tem-a-cor-do-uid", (px & 0xFFFFFF) == want || ((px >> 16 & 255) - (want >> 16 & 255) + 255) % 255 < 6);
        check("cores-de-uids-vizinhos-diferem", icon_color(10000) != icon_color(10001) && icon_color(10001) != icon_color(10002));
        // o nome aparece abaixo do icone: ha pixel claro na faixa do rotulo
        bool label = false;
        const int ly = y + ch * 7 / 10;
        for (int yy = ly; yy < y + ch && !label; yy++)
            for (int xx = x; xx < x + cw; xx++) label = label || ((at(b, W, xx, yy) >> 8 & 255) > 0xB0);
        check("rotulo-desenhado-abaixo-do-icone", label);
        // nada de rotulo vaza para a celula do lado: coluna de folga entre os textos (margem de 6 px)
        bool leak = false;
        for (int yy = ly; yy < y + ch; yy++)
            for (int xx = x + cw - 5; xx < x + cw + 5; xx++) leak = leak || ((at(b, W, xx, yy) >> 8 & 255) > 0xB0);
        check("rotulo-comprido-corta-na-celula", !leak);
        // pressionado: a celula fica mais clara
        std::vector<uint32_t> b2(size_t(W) * H, 0);
        Surface s2 = {reinterpret_cast<uint8_t*>(b2.data()), uint32_t(W * 4), uint32_t(W), uint32_t(H)};
        draw_home(s2, font, apps, 12, g, 0, 0);
        check("pressionado-clareia-a-celula", (at(b2, W, x + 6, y + ch / 2) & 0xFF) > (at(b, W, x + 6, y + ch / 2) & 0xFF));
        check("pressionado-nao-mexe-na-celula-do-lado", at(b2, W, x + cw + 20, y + ch - 3) == at(b, W, x + cw + 20, y + ch - 3));
    }
    {  // rolagem e limites: nada fora do buffer, qualquer rolagem
        const GridLayout g = grid_layout(W, H, 12);
        std::vector<uint32_t> b(size_t(W + 16) * (H + 16), 0x5A5A5A5Au);
        Surface s = {reinterpret_cast<uint8_t*>(b.data() + 8 * (W + 16) + 8), uint32_t((W + 16) * 4), uint32_t(W), uint32_t(H)};
        const int32_t sc[] = {0, 1, 100, 400, 100000, -400, -100000, 2147483647, -2147483647 - 1};
        for (int32_t v : sc) draw_home(s, font, apps, 12, g, v, 3);
        bool guard = true;
        for (int y = 0; y < H + 16; y++)
            for (int x = 0; x < W + 16; x++) {
                const bool inside = x >= 8 && x < 8 + W && y >= 8 && y < 8 + H;
                if (!inside && b[size_t(y) * (W + 16) + x] != 0x5A5A5A5Au) guard = false;
            }
        check("nenhuma-rolagem-escreve-fora", guard);
    }
    {  // nomes hostis e fonte ausente
        AppEntry bad[4] = {app(10000, "\xFF\xFE\xC0\x80 torto"), app(10001, "   "), app(10002, "\xE2\x82"), app(10003, "")};
        std::vector<uint32_t> b(size_t(W) * H, 0);
        Surface s = {reinterpret_cast<uint8_t*>(b.data()), uint32_t(W * 4), uint32_t(W), uint32_t(H)};
        const GridLayout g = grid_layout(W, H, 4);
        draw_home(s, font, bad, 4, g, 0, -1);
        memset(bad[0].name, 'W', sizeof bad[0].name);  // sem zero final: o desenho nao pode ler alem
        draw_home(s, font, bad, 4, g, 0, -1);
        check("nomes-hostis-nao-quebram", true);
        Font none;
        draw_home(s, none, apps, 12, grid_layout(W, H, 12), 0, 1);
        check("sem-fonte-desenha-so-os-quadrados", (at(b, W, 100, 100) >> 24) == 255);
        // contagem de apps menor que a da grade e maior que a da grade
        draw_home(s, font, apps, 3, grid_layout(W, H, 12), 0, -1);
        draw_home(s, font, apps, 12, grid_layout(W, H, 3), 0, -1);
        check("n-e-grade-diferentes-nao-passam-do-vetor", true);
        draw_home(s, font, apps, 12, grid_layout(W, H, 12), 0, 99);
        draw_home(s, font, apps, 12, grid_layout(W, H, 12), 0, -7);
        check("pressed-fora-da-lista-ignorado", true);
    }
    {  // superficies pequenas e nulas
        uint32_t one[1] = {0};
        Surface s = {reinterpret_cast<uint8_t*>(one), 4, 1, 1};
        draw_home(s, font, apps, 12, grid_layout(1, 1, 12), 0, 0);
        Surface z = {nullptr, 0, 10, 10};
        draw_home(z, font, apps, 12, grid_layout(10, 10, 12), 0, 0);
        Surface e = {reinterpret_cast<uint8_t*>(one), 4, 0, 0};
        draw_home(e, font, apps, 12, grid_layout(1, 1, 12), 0, 0);
        check("superficie-minima-e-nula-nao-quebram", true);
    }
    {  // retangulo arredondado
        std::vector<uint32_t> b(20 * 20, 0);
        Surface s = {reinterpret_cast<uint8_t*>(b.data()), 80, 20, 20};
        fill_round_rect(s, 2, 2, 16, 16, 6, 0xFFFFFF, 255);
        check("quina-fica-vazia", at(b, 20, 2, 2) == 0 && at(b, 20, 17, 17) == 0);
        check("centro-cheio", at(b, 20, 10, 10) == 0xFFFFFFFFu);
        check("meio-da-borda-cheio", at(b, 20, 10, 2) == 0xFFFFFFFFu && at(b, 20, 2, 10) == 0xFFFFFFFFu);
        check("fora-do-retangulo-intocado", at(b, 20, 1, 10) == 0 && at(b, 20, 18, 10) == 0);
        fill_round_rect(s, -50, -50, 30, 30, 4, 0xFF0000, 255);
        fill_round_rect(s, 10, 10, 1000000, 1000000, 9999, 0xFF0000, 255);
        fill_round_rect(s, 0, 0, -5, 5, 1, 0xFF0000, 255);
        fill_round_rect(s, 0, 0, 5, 5, -1, 0xFF0000, 0);
        check("retangulo-fora-gigante-ou-negativo-nao-quebra", true);
        std::vector<uint32_t> c(4, 0);
        Surface t = {reinterpret_cast<uint8_t*>(c.data()), 8, 2, 2};
        fill_round_rect(t, 0, 0, 2, 2, 0, 0x102030, 128);
        const uint8_t* p = reinterpret_cast<uint8_t*>(&c[0]);
        check("meia-transparencia-pre-multiplicada", p[3] == 128 && p[2] == (0x10 * 128 + 127) / 255 && p[0] == (0x30 * 128 + 127) / 255);
    }
    return done();
}
