// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "splash_draw.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

// img de w*h com pixel i = (i+1, i+101, i+201) mod 256, para saber de onde cada byte veio
static std::vector<uint8_t> make_img(int w, int h) {
    std::vector<uint8_t> v(size_t(w) * h * 3);
    for (size_t i = 0; i < size_t(w) * h; i++) {
        v[i * 3] = uint8_t(i + 1);
        v[i * 3 + 1] = uint8_t(i + 101);
        v[i * 3 + 2] = uint8_t(i + 201);
    }
    return v;
}

int main() {
    {  // centraliza, 4 bytes por pixel, linha com folga; guardas ao redor
        const int W = 10, H = 8, stride = 48;  // 10*4=40 + 8 de folga
        std::vector<uint8_t> mem(size_t(stride) * H + 64, 0xEE);
        uint8_t* fb = mem.data() + 32;
        std::vector<uint8_t> img = make_img(4, 2);
        const FbGeometry g = {W, H, stride, 4};
        check("ok", splash_blit(fb, size_t(stride) * H, g, {img.data(), 4, 2}));
        // origem em x=3, y=3
        const uint8_t* p = fb + 3 * stride + 3 * 4;
        check("primeiro-pixel", p[0] == 1 && p[1] == 101 && p[2] == 201);
        check("quarto-byte-intacto", p[3] == 0xEE);
        const uint8_t* q = fb + 4 * stride + 6 * 4;  // pixel (3,1) da imagem = indice 7
        check("ultimo-pixel", q[0] == 8 && q[1] == 108 && q[2] == 208);
        check("fora-da-imagem-intacto", fb[0] == 0xEE && fb[3 * stride + 2 * 4] == 0xEE && fb[3 * stride + 7 * 4] == 0xEE && fb[5 * stride + 3 * 4] == 0xEE);
        bool guards = true;
        for (int i = 0; i < 32; i++) guards = guards && mem[i] == 0xEE;
        for (size_t i = 32 + size_t(stride) * H; i < mem.size(); i++) guards = guards && mem[i] == 0xEE;
        check("nao-escreve-fora-da-memoria", guards);
    }
    {  // 3 bytes por pixel
        std::vector<uint8_t> mem(3 * 4 * 4, 0);
        std::vector<uint8_t> img = make_img(2, 2);
        check("bpp3-ok", splash_blit(mem.data(), mem.size(), {4, 4, 12, 3}, {img.data(), 2, 2}));
        const uint8_t* p = mem.data() + 1 * 12 + 1 * 3;
        check("bpp3-pixel", p[0] == 1 && p[1] == 101 && p[2] == 201 && p[3] == 2);
    }
    {  // imagem maior que a tela: corta, sem sair
        std::vector<uint8_t> mem(5 * 4 * 3 + 16, 0xEE);
        std::vector<uint8_t> img = make_img(8, 6);
        check("corta-ok", splash_blit(mem.data() + 8, 5 * 4 * 3, {5, 4, 15, 3}, {img.data(), 8, 6}));
        check("corta-origem", mem[8] == 1 && mem[9] == 101);
        check("corta-segunda-linha", mem[8 + 15] == uint8_t(8 + 1));  // pixel (0,1) da imagem: indice 8
        bool guards = true;
        for (int i = 0; i < 8; i++) guards = guards && mem[i] == 0xEE;
        for (size_t i = 8 + 60; i < mem.size(); i++) guards = guards && mem[i] == 0xEE;
        check("corta-nao-sai", guards);
    }
    {  // recusas: nada e escrito
        std::vector<uint8_t> mem(1000, 0xEE);
        std::vector<uint8_t> img = make_img(2, 2);
        const SplashImage si = {img.data(), 2, 2};
        auto untouched = [&] {
            for (uint8_t b : mem)
                if (b != 0xEE) return false;
            return true;
        };
        check("bpp-2", !splash_blit(mem.data(), mem.size(), {10, 10, 20, 2}, si) && untouched());
        check("bpp-5", !splash_blit(mem.data(), mem.size(), {10, 10, 50, 5}, si) && untouched());
        check("stride-curto", !splash_blit(mem.data(), mem.size(), {10, 10, 20, 4}, si) && untouched());
        check("memoria-curta", !splash_blit(mem.data(), 100, {10, 10, 40, 4}, si) && untouched());
        check("memoria-exata-cabe", splash_blit(mem.data(), 40 * 9 + 40, {10, 10, 40, 4}, si));
        std::fill(mem.begin(), mem.end(), 0xEE);
        check("um-byte-a-menos", !splash_blit(mem.data(), 40 * 9 + 39, {10, 10, 40, 4}, si) && untouched());
        check("tela-zero", !splash_blit(mem.data(), mem.size(), {0, 10, 40, 4}, si) && !splash_blit(mem.data(), mem.size(), {10, 0, 40, 4}, si));
        check("imagem-zero", !splash_blit(mem.data(), mem.size(), {10, 10, 40, 4}, {img.data(), 0, 2}));
        check("ponteiros-nulos", !splash_blit(nullptr, 10, {1, 1, 4, 4}, si) && !splash_blit(mem.data(), mem.size(), {10, 10, 40, 4}, {nullptr, 2, 2}));
        check("negativos", !splash_blit(mem.data(), mem.size(), {-1, 10, 40, 4}, si) && !splash_blit(mem.data(), mem.size(), {10, 10, -40, 4}, si));
    }
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
