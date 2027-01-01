// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A tela de boot sozinha, sobre uma cena comum: borrao grande, nitido e saida.
#include "bootanim.h"

#include <stdio.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

constexpr uint32_t W = 450, H = 1040;
static std::vector<uint32_t> fb(W * H);

static void paint(Scene& s) {
    Rect r[kDamageMax];
    s.compose(reinterpret_cast<uint8_t*>(fb.data()), W * 4, r);
}
struct Look {
    uint32_t lit = 0, full = 0, peak = 0, left = W, right = 0;
};
static Look look() {
    Look l;
    for (size_t i = 0; i < fb.size(); i++) {
        const uint32_t v = fb[i] & 0xFF, x = uint32_t(i % W);
        if (v > 8 && x < l.left) l.left = x;
        if (v > 8 && x > l.right) l.right = x;
        if (v > 0) l.lit++;
        if (v > 250) l.full++;
        if (v > l.peak) l.peak = v;
    }
    return l;
}

int main() {
    const uint64_t ms = 1000000ull, t0 = 5000 * ms;
    {
        Scene s(W, H);
        BootAnim b;
        check("sobe e cria a camada", b.start(s, t0) && b.active() && s.exists(BootAnim::kLayerId));
        paint(s);
        check("comeca todo preto", look().lit == 0);
        check("pede o primeiro passo na hora", b.wait_ms(t0, false) <= 33);
        b.advance(s, t0 + 250 * ms, false);
        paint(s);
        const Look blur = look();
        check("depois surge um borrao", blur.lit > 0 && blur.full == 0);
        for (uint64_t t = 280; t <= 1300; t += 33) b.advance(s, t0 + t * ms, false);
        paint(s);
        const Look sharp = look();
        check("no fim o texto esta nitido", sharp.peak == 255 && sharp.full > 500);
        check("o borrao e mais largo que o nome final", blur.right - blur.left > sharp.right - sharp.left + 40);
        check("sem launcher continua na tela", b.active() && b.wait_ms(t0 + 1300 * ms, false) > 20000);
        b.advance(s, t0 + 1700 * ms, true);
        check("com o launcher pronto, sai", !b.active() && !s.exists(BootAnim::kLayerId) && s.has_damage());
        check("inativa nao pede nada", b.wait_ms(t0 + 1700 * ms, true) == -1);
    }
    {
        Scene s(W, H);
        BootAnim b;
        b.start(s, t0);
        b.advance(s, t0 + 500 * ms, true);
        check("launcher cedo nao corta a animacao", b.active());
        b.advance(s, t0 + 40000 * ms, false);
        check("sem launcher, desiste depois do teto", !b.active());
    }
    for (const auto& sz : {std::pair<uint32_t, uint32_t>{1, 1}, {64, 48}, {2000, 100}}) {
        Scene s(sz.first, sz.second);
        BootAnim b;
        const bool ok = b.start(s, t0);
        for (uint64_t t = 0; t <= 2400; t += 33) b.advance(s, t0 + t * ms, false);
        check("tela de tamanho incomum nao quebra", ok && b.active());
    }
    return failures ? 1 : 0;
}
