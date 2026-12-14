// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// blend.h conferido contra contas simples, canal por canal, em todos os valores.
#include "blend.h"

#include <stdio.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
static uint32_t ch(uint32_t p, int i) { return (p >> (8 * i)) & 255; }
static uint32_t mk(uint32_t b, uint32_t g, uint32_t r, uint32_t a) { return b | (g << 8) | (r << 16) | (a << 24); }

int main() {
    {  // mul_pair e scale: todos os pares (valor, m), nos quatro canais
        bool ok = true;
        for (uint32_t v = 0; v < 256 && ok; v++)
            for (uint32_t m = 0; m < 256 && ok; m++) {
                const uint32_t want = (v * m + 127) / 255;
                for (int c = 0; c < 4; c++) {
                    const uint32_t p = (v << (8 * c)) | (c == 0 ? 0x00000000u : 0u);
                    if (ch(px::scale(p, m), c) != want) ok = false;
                    for (int o = 0; o < 4; o++)
                        if (o != c && ch(px::scale(p, m), o) != 0) ok = false;  // nao vaza para o vizinho
                }
            }
        check("scale-exato-e-sem-vazamento", ok);
        check("scale-255-e-identidade", px::scale(0x12345678u, 255) == 0x12345678u);
        check("scale-0-zera", px::scale(0xFFFFFFFFu, 0) == 0);
        check("scale-4-canais-juntos", px::scale(mk(255, 128, 64, 255), 128) == mk(128, 64, 32, 128));
    }
    {  // add_sat: todos os pares, em cada canal
        bool ok = true;
        for (uint32_t a = 0; a < 256 && ok; a++)
            for (uint32_t b = 0; b < 256 && ok; b++) {
                const uint32_t want = a + b > 255 ? 255 : a + b;
                for (int c = 0; c < 4; c++) {
                    const uint32_t r = px::add_sat(a << (8 * c), b << (8 * c));
                    if (ch(r, c) != want) ok = false;
                    for (int o = 0; o < 4; o++)
                        if (o != c && ch(r, o) != 0) ok = false;
                }
            }
        check("add-sat-exato-e-sem-vazamento", ok);
        check("add-sat-4-canais", px::add_sat(mk(200, 10, 255, 1), mk(100, 20, 1, 255)) == mk(255, 30, 255, 255));
    }
    {  // over
        check("over-opaco-cobre", px::over(mk(1, 2, 3, 255), mk(9, 9, 9, 255)) == mk(1, 2, 3, 255));
        check("over-transparente-deixa-o-fundo", px::over(0, mk(9, 8, 7, 255)) == mk(9, 8, 7, 255));
        // meio-transparente (pre-multiplicado: 50% de branco = 128,128,128,128) sobre preto opaco
        check("over-meio-branco-sobre-preto", px::over(mk(128, 128, 128, 128), mk(0, 0, 0, 255)) == mk(128, 128, 128, 255));
        bool ok = true;  // conta de referencia canal a canal, em todos os alfas
        for (uint32_t a = 0; a < 256 && ok; a++)
            for (uint32_t d = 0; d < 256 && ok; d += 5) {
                const uint32_t src = mk(a / 2, a / 3, a, a);
                const uint32_t dst = mk(d, 255 - d, d / 2, 255);
                const uint32_t r = px::over(src, dst);
                for (int c = 0; c < 4; c++) {
                    uint32_t want = ch(src, c) + (ch(dst, c) * (255 - a) + 127) / 255;
                    if (want > 255) want = 255;
                    if (ch(r, c) != want) ok = false;
                }
            }
        check("over-igual-a-conta-simples", ok);
        check("over-buffer-que-viola-o-pre-multiplicado-satura", px::over(mk(255, 255, 255, 10), mk(255, 255, 255, 255)) != 0 &&
                                                                   ch(px::over(mk(255, 255, 255, 10), mk(255, 255, 255, 255)), 2) == 255);
    }
    {  // lerp
        bool ok = true;
        for (uint32_t a = 0; a < 256 && ok; a += 3)
            for (uint32_t b = 0; b < 256 && ok; b += 7)
                for (uint32_t f = 0; f <= 256 && ok; f += 17) {
                    const uint32_t want = (a * (256 - f) + b * f) >> 8;
                    for (int c = 0; c < 4; c++)
                        if (ch(px::lerp(a << (8 * c), b << (8 * c), f), c) != want) ok = false;
                }
        check("lerp-igual-a-conta-simples", ok);
        check("lerp-0-e-a", px::lerp(0x11223344u, 0xAABBCCDDu, 0) == 0x11223344u);
        check("lerp-256-e-b", px::lerp(0x11223344u, 0xAABBCCDDu, 256) == 0xAABBCCDDu);
        check("lerp-meio-de-0-e-255-e-127", ch(px::lerp(0, 0xFFFFFFFFu, 128), 1) == 127);
    }
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
