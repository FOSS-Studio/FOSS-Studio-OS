// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../fit.h"

#include <stdio.h>
#include <string.h>

#include <vector>

static int g_fail = 0, g_total = 0;
static void check(const char* name, bool ok) {
    g_total++;
    if (!ok) {
        printf("FALHOU %s\n", name);
        g_fail++;
    }
}

int main() {
    {  // mesma proporcao
        Fit f = fit_make(1280, 800, 640, 400);
        check("metade-exata", f.dx == 0 && f.dy == 0 && f.dw == 640 && f.dh == 400);
        int32_t gx, gy;
        fit_to_guest(f, 320, 200, &gx, &gy);
        check("centro-volta-ao-centro", gx == 640 && gy == 400);
        fit_to_guest(f, 0, 0, &gx, &gy);
        check("canto-0-0", gx == 0 && gy == 0);
        fit_to_guest(f, 639, 399, &gx, &gy);
        check("ultimo-pixel-nao-passa-da-tela", gx <= 1279 && gy <= 799 && gx >= 1276 && gy >= 797);
    }
    {  // janela mais larga: bordas dos lados
        Fit f = fit_make(100, 100, 300, 100);
        check("quadrado-em-janela-larga", f.dw == 100 && f.dh == 100 && f.dx == 100 && f.dy == 0);
        int32_t gx, gy;
        fit_to_guest(f, 0, 50, &gx, &gy);
        check("borda-esquerda-vai-a-coluna-0", gx == 0 && gy == 50);
        fit_to_guest(f, 299, 50, &gx, &gy);
        check("borda-direita-vai-a-ultima-coluna", gx == 99);
        fit_to_guest(f, -50, -50, &gx, &gy);
        check("fora-da-janela-e-preso", gx == 0 && gy == 0);
        fit_to_guest(f, 5000, 5000, &gx, &gy);
        check("longe-demais-e-preso", gx == 99 && gy == 99);
    }
    {  // janela mais alta
        Fit f = fit_make(200, 100, 100, 300);
        check("largo-em-janela-alta", f.dw == 100 && f.dh == 50 && f.dx == 0 && f.dy == 125);
    }
    {  // ampliar
        Fit f = fit_make(10, 10, 100, 100);
        int32_t gx, gy;
        fit_to_guest(f, 99, 99, &gx, &gy);
        check("ampliando-ultimo-pixel", gx == 9 && gy == 9);
        fit_to_guest(f, 55, 15, &gx, &gy);
        check("ampliando-meio", gx == 5 && gy == 1);
    }
    {  // degenerados
        Fit f = fit_make(0, 0, 10, 10);
        int32_t gx = 9, gy = 9;
        fit_to_guest(f, 5, 5, &gx, &gy);
        check("tela-zero-nao-divide", gx == 0 && gy == 0);
        Fit g = fit_make(1000, 1, 3, 3);
        check("muito-fina-ainda-tem-1-pixel", g.dw == 3 && g.dh >= 1);
        Fit h = fit_make(10, 10, 0, 5);
        check("janela-zero", h.dw == 0);
        DRect r = fit_dest_rect(h, 0, 0, 5, 5);
        check("dest-rect-sem-janela-e-vazio", r.x0 == r.x1);
    }
    {  // retangulo do guest -> janela cobre todos os pixels
        Fit f = fit_make(1280, 800, 333, 211);
        bool ok = true;
        for (uint32_t gx = 0; gx < 1280; gx += 97)
            for (uint32_t gy = 0; gy < 800; gy += 61) {
                DRect r = fit_dest_rect(f, gx, gy, 13, 7);
                // todo pixel da janela cuja origem esta no retangulo tem de cair dentro de r
                for (int32_t y = f.dy; y < f.dy + int32_t(f.dh); y++)
                    for (int32_t x = f.dx; x < f.dx + int32_t(f.dw); x++) {
                        int32_t sx, sy;
                        fit_to_guest(f, x, y, &sx, &sy);
                        const bool src_in = sx >= int32_t(gx) && sx < int32_t(gx + 13) && sy >= int32_t(gy) && sy < int32_t(gy + 7);
                        const bool dst_in = x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1;
                        if (src_in && !dst_in) ok = false;
                    }
            }
        check("dano-cobre-todo-pixel-da-janela-que-mudou", ok);
        DRect all = fit_dest_rect(f, 0, 0, 1280, 800);
        check("tela-toda-cobre-a-area", all.x0 == f.dx && all.y0 == f.dy && all.x1 == f.dx + int32_t(f.dw) && all.y1 == f.dy + int32_t(f.dh));
    }
    {  // desenho: cores certas, bordas pretas, nada fora do buffer
        const uint32_t fw = 4, fh = 2, ww = 12, wh = 8;
        uint8_t src[fw * fh * 4];
        for (uint32_t y = 0; y < fh; y++)
            for (uint32_t x = 0; x < fw; x++) {
                uint8_t* p = src + (y * fw + x) * 4;
                p[0] = uint8_t(10 + x);
                p[1] = uint8_t(20 + y);
                p[2] = 200;
                p[3] = 0;
            }
        Fit f = fit_make(fw, fh, ww, wh);  // 12x6 com bordas de 1 linha em cima e embaixo
        check("layout-do-desenho", f.dw == 12 && f.dh == 6 && f.dx == 0 && f.dy == 1);
        const uint32_t os = ww * 4 + 8;  // stride com folga
        std::vector<uint8_t> out(size_t(os) * wh + 64, 0xEE);
        const size_t guard = size_t(os) * wh;
        fit_render(f, src, fw * 4, out.data(), os, DRect{0, 0, int32_t(ww), int32_t(wh)});
        bool ok = true;
        for (uint32_t y = 0; y < wh; y++)
            for (uint32_t x = 0; x < ww; x++) {
                const uint8_t* o = &out[y * os + x * 4];
                if (y == 0 || y == 7) ok = ok && o[0] == 0 && o[1] == 0 && o[2] == 0;
                else ok = ok && o[0] == 10 + x * fw / ww && o[1] == 20 + (y - 1) * fh / 6 && o[2] == 200;
            }
        check("cores-e-bordas-pretas", ok);
        bool guard_ok = true;
        for (size_t i = guard; i < out.size(); i++) guard_ok = guard_ok && out[i] == 0xEE;
        for (uint32_t y = 0; y < wh; y++)
            for (uint32_t k = ww * 4; k < os; k++) guard_ok = guard_ok && out[y * os + k] == 0xEE;
        check("nao-escreve-fora-da-janela", guard_ok);
        // area parcial so mexe na area
        std::fill(out.begin(), out.end(), 0xEE);
        fit_render(f, src, fw * 4, out.data(), os, DRect{3, 2, 5, 4});
        bool part = true;
        for (uint32_t y = 0; y < wh; y++)
            for (uint32_t x = 0; x < ww; x++) {
                const bool in = x >= 3 && x < 5 && y >= 2 && y < 4;
                part = part && ((out[y * os + x * 4] != 0xEE) == in);
            }
        check("area-parcial-so-mexe-na-area", part);
        // retangulo maluco e cortado
        std::fill(out.begin(), out.end(), 0xEE);
        fit_render(f, src, fw * 4, out.data(), os, DRect{-100, -100, 5000, 5000});
        bool cut = true;
        for (size_t i = guard; i < out.size(); i++) cut = cut && out[i] == 0xEE;
        check("retangulo-maior-que-a-janela-e-cortado", cut && out[0] == 0);
        fit_render(f, src, fw * 4, out.data(), os, DRect{5, 5, 5, 9});
        fit_render(f, src, fw * 4, out.data(), os, DRect{9, 9, 3, 3});
        check("retangulos-vazios-ou-invertidos-ok", true);
    }
    if (g_fail) {
        printf("%d FALHOU de %d\n", g_fail, g_total);
        return 1;
    }
    printf("todos os testes passaram (%d)\n", g_total);
    return 0;
}
