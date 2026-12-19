// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../text.h"
#include "check.h"

#include <stdlib.h>
#include <string.h>
#include <vector>

#ifndef FONT_PATH
#define FONT_PATH "../fonts/DejaVuSans.ttf"
#endif

static int cp_of(const char* s) { size_t i = 0; return utf8_next(s, &i); }
static int count_lit(const Surface& s) {  // pixels que deixaram de ser 0
    int n = 0;
    for (uint32_t y = 0; y < s.h; y++)
        for (uint32_t x = 0; x < s.w * 4; x++) n += s.px[size_t(y) * s.stride + x] != 0;
    return n;
}

int main() {
    // UTF-8
    {
        size_t i = 0;
        check("utf8-ascii", cp_of("A") == 'A');
        check("utf8-2-bytes", cp_of("\xC3\xA9") == 0xE9);
        check("utf8-3-bytes", cp_of("\xE2\x82\xAC") == 0x20AC);
        check("utf8-4-bytes", cp_of("\xF0\x9F\x98\x80") == 0x1F600);
        check("utf8-fim", cp_of("") == 0);
        check("utf8-continuacao-solta", cp_of("\x80") == '?');
        check("utf8-superlongo-C0-80", cp_of("\xC0\x80") == '?');
        check("utf8-superlongo-E0", cp_of("\xE0\x80\x80") == '?');
        check("utf8-substituto-D800", cp_of("\xED\xA0\x80") == '?');
        check("utf8-acima-de-10FFFF", cp_of("\xF4\x90\x80\x80") == '?');
        check("utf8-F8", cp_of("\xF8\x88\x80\x80\x80") == '?');
        check("utf8-cortado-no-fim", cp_of("\xE2\x82") == '?');
        const char* s = "\xE2\x82";  // cortado: avanca 1 byte, nao pula o zero
        i = 0;
        utf8_next(s, &i);
        check("utf8-torto-avanca-um-byte", i == 1);
        const char* z = "\xC3";
        i = 0;
        utf8_next(z, &i);
        check("utf8-meio-caractere-antes-do-zero-nao-passa-do-zero", i == 1 && z[i] == 0);
        i = 0;
        const char* two = "a\xC3\xA9z";
        check("utf8-sequencia", utf8_next(two, &i) == 'a' && utf8_next(two, &i) == 0xE9 && i == 3 && utf8_next(two, &i) == 'z' && utf8_next(two, &i) == 0);
    }
    Font f;
    check("sem-fonte-nao-carregada", !f.loaded() && f.measure("abc", 20) == 0);
    {
        uint32_t px[16 * 4] = {0};
        Surface s = {reinterpret_cast<uint8_t*>(px), 16 * 4, 16, 4};
        check("sem-fonte-draw-nao-faz-nada", f.draw(s, 0, 0, 12, 0xFFFFFF, 255, "abc", 100) == 0 && count_lit(s) == 0);
    }
    check("arquivo-inexistente", !f.load("/nao/existe.ttf") && !f.loaded());
    check("lixo-nao-e-fonte", !f.load_mem(reinterpret_cast<const uint8_t*>("isto nao e uma fonte de jeito nenhum"), 36) && !f.loaded());
    check("curto-demais-recusado", !f.load_mem(reinterpret_cast<const uint8_t*>("abc"), 3) && !f.load_mem(nullptr, 100));
    check("carrega-dejavu", f.load(FONT_PATH) && f.loaded());
    check("fonte-ruim-depois-nao-desfaz-a-boa", !f.load_mem(reinterpret_cast<const uint8_t*>("isto nao e uma fonte de jeito nenhum"), 36) && f.loaded() && f.measure("abc", 20) > 0);
    {
        const int w10 = f.measure("Hello", 10), w20 = f.measure("Hello", 20);
        check("largura-cresce-com-o-tamanho", w10 > 0 && w20 > w10 && w20 >= 2 * w10 - 6 && w20 <= 2 * w10 + 6);
        check("texto-vazio-largura-0", f.measure("", 20) == 0);
        check("controle-nao-conta", f.measure("a\tb\n\x7f", 20) == f.measure("ab", 20));
        check("tamanho-absurdo-limitado", f.measure("a", 100000) == f.measure("a", 200) && f.measure("a", -5) == f.measure("a", 4));
        check("altura-de-linha", f.line_height(20) >= 20 && f.line_height(20) < 40);
        check("acento-tem-largura", f.measure("\xC3\xA9", 20) > 0);
        check("emoji-sem-glifo-vira-interrogacao", f.measure("\xF0\x9F\x98\x80", 20) == f.measure("?", 20) || f.measure("\xF0\x9F\x98\x80", 20) > 0);
    }
    {  // desenhar
        const int W = 120, H = 40;
        std::vector<uint32_t> buf(size_t(W) * H, 0);
        Surface s = {reinterpret_cast<uint8_t*>(buf.data()), uint32_t(W * 4), uint32_t(W), uint32_t(H)};
        const int w = f.draw(s, 4, 4, 20, 0xFF8000, 255, "Hi", W);
        check("draw-devolve-a-largura", w == f.measure("Hi", 20));
        check("draw-acendeu-pixels", count_lit(s) > 50);
        // cor pre-multiplicada: nenhum canal passa do alpha
        bool pm = true;
        for (uint32_t v : buf) {
            const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
            if (p[0] > p[3] || p[1] > p[3] || p[2] > p[3]) pm = false;
        }
        check("draw-pre-multiplicado", pm);
        // laranja: R >= G >= B nos pixels cheios
        bool cor = false;
        for (uint32_t v : buf) {
            const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
            if (p[3] == 255) cor = cor || (p[2] == 255 && p[1] == 0x80 && p[0] == 0);
        }
        check("draw-cor-certa-no-miolo-da-letra", cor);
        std::fill(buf.begin(), buf.end(), 0u);
        f.draw(s, 4, 4, 20, 0xFFFFFF, 0, "Hi", W);
        check("alpha-0-nao-desenha", count_lit(s) == 0);
        // fora da superficie: nada escrito alem (guarda dos lados)
        std::vector<uint32_t> big(size_t(W + 8) * (H + 8), 0xAAAAAAAAu);
        Surface in = {reinterpret_cast<uint8_t*>(big.data() + 4 * (W + 8) + 4), uint32_t((W + 8) * 4), uint32_t(W), uint32_t(H)};
        f.draw(in, -30, -10, 40, 0xFFFFFF, 255, "Wide text hanging out", 1000);
        f.draw(in, W - 10, H - 5, 40, 0xFFFFFF, 255, "Right edge", 1000);
        bool guard = true;
        for (int y = 0; y < H + 8; y++)
            for (int x = 0; x < W + 8; x++) {
                const bool inside = x >= 4 && x < 4 + W && y >= 4 && y < 4 + H;
                if (!inside && big[size_t(y) * (W + 8) + x] != 0xAAAAAAAAu) guard = false;
            }
        check("cortado-na-borda-sem-escrever-fora", guard);
    }
    {  // reticencias
        const int full = f.measure("Calculadora de bolso", 18);
        const int W = full + 20;
        std::vector<uint32_t> buf(size_t(W) * 30, 0);
        Surface s = {reinterpret_cast<uint8_t*>(buf.data()), uint32_t(W * 4), uint32_t(W), 30};
        check("cabe-inteiro-sem-reticencias", f.draw(s, 0, 0, 18, 0xFFFFFF, 255, "Calculadora de bolso", full) == full);
        const int lim = full / 2;
        const int w = f.draw(s, 0, 0, 18, 0xFFFFFF, 255, "Calculadora de bolso", lim);
        check("nao-cabe-corta-dentro-do-limite", w > 0 && w <= lim);
        check("corte-tem-reticencias-no-fim", w > f.measure("...", 18));
        check("limite-menor-que-as-reticencias-nao-desenha", f.draw(s, 0, 0, 18, 0xFFFFFF, 255, "Calculadora", f.measure("...", 18) - 1) == 0);
        check("limite-zero-ou-negativo", f.draw(s, 0, 0, 18, 0xFFFFFF, 255, "abc", 0) == 0 && f.draw(s, 0, 0, 18, 0xFFFFFF, 255, "abc", -4) == 0);
        const int w2 = f.draw(s, 0, 0, 18, 0xFFFFFF, 255, "\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC", f.measure("\xE2\x82\xAC\xE2\x82\xAC\xE2\x82\xAC", 18));
        check("corte-nao-quebra-no-meio-de-caractere", w2 > 0);
    }
    {  // hostil: nao quebra
        std::vector<uint32_t> buf(64 * 32, 0);
        Surface s = {reinterpret_cast<uint8_t*>(buf.data()), 64 * 4, 64, 32};
        char junk[300];
        for (int k = 0; k < 300; k++) junk[k] = char(1 + (k * 37) % 255);
        junk[299] = 0;
        f.draw(s, 0, 0, 16, 0xFFFFFF, 255, junk, 64);
        f.measure(junk, 16);
        check("bytes-qualquer-nao-quebram", true);
        std::vector<char> longo(100000, 'W');
        longo.back() = 0;
        const int w = f.measure(longo.data(), 200);
        check("texto-enorme-largura-limitada", w > 0 && w <= (1 << 24) + 400);
        check("texto-enorme-desenha-so-o-que-cabe", f.draw(s, 0, 0, 16, 0xFFFFFF, 255, longo.data(), 64) <= 64);
        for (int i = 0; i < 2000; i++) f.draw(s, 0, 0, 8 + i % 40, 0xFFFFFF, 255, "Cache de glifos \xC3\xA9\xC3\xA7 1234567890", 64);
        check("cache-de-glifos-aguenta-colisao", true);
    }
    return done();
}
