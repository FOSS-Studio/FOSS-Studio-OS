// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../demoapp.h"
#include "../../launcher/tests/check.h"

#include <string.h>
#include <vector>

static uint32_t at(const std::vector<uint8_t>& b, uint32_t stride, int x, int y) {
    uint32_t v;
    memcpy(&v, b.data() + size_t(y) * stride + size_t(x) * 4, 4);
    return v;
}

static int whites(const std::vector<uint8_t>& b, uint32_t w, uint32_t h) {
    int n = 0;
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) n += at(b, w * 4, int(x), int(y)) == 0xFFFFFFFFu;
    return n;
}

int main() {
    const uint32_t W = 480, H = 800;
    std::vector<uint8_t> a(W * H * 4), b(W * H * 4);
    demo_draw(a.data(), W * 4, W, H, 10010);
    demo_draw(b.data(), W * 4, W, H, 10011);
    check("fundo-e-a-cor-do-uid", at(a, W * 4, 2, 2) == demo_bg(10010) && at(a, W * 4, W - 3, H - 3) == demo_bg(10010));
    check("o-fundo-e-opaco-e-escuro", (demo_bg(10010) >> 24) == 0xFF && ((demo_bg(10010) >> 16) & 0xFF) < 200 && ((demo_bg(10010) >> 8) & 0xFF) < 200 && (demo_bg(10010) & 0xFF) < 200);
    check("uids-diferentes-dao-cores-diferentes", demo_bg(10010) != demo_bg(10011));
    check("tem-digitos-brancos", whites(a, W, H) > 500);
    check("uids-diferentes-desenham-diferente", memcmp(a.data(), b.data(), a.size()) != 0);
    // o 8 acende todos os segmentos, o 1 so dois: mais branco no 8
    std::vector<uint8_t> o(W * H * 4), u(W * H * 4);
    demo_draw(o.data(), W * 4, W, H, 88888);
    demo_draw(u.data(), W * 4, W, H, 11111);
    check("oito-acende-mais-que-um", whites(o, W, H) > 2 * whites(u, W, H));
    check("os-digitos-ficam-no-meio", at(o, W * 4, 2, 2) != 0xFFFFFFFFu && at(o, W * 4, W / 2, H / 2 - 1) != 0);
    // tela minuscula: so a cor, sem escrever fora
    std::vector<uint8_t> s(4 * 4 * 4, 0xAB);
    demo_draw(s.data(), 16, 4, 4, 10010);
    check("tela-minuscula-so-a-cor", at(s, 16, 0, 0) == demo_bg(10010) && at(s, 16, 3, 3) == demo_bg(10010));
    // uid 0 e uid de 10 digitos nao quebram
    std::vector<uint8_t> z(W * H * 4);
    demo_draw(z.data(), W * 4, W, H, 0);
    demo_draw(z.data(), W * 4, W, H, 4294967295u);
    check("uid-0-e-uid-maximo-nao-quebram", whites(z, W, H) > 0);
    return done();
}
