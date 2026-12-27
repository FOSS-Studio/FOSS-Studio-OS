// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// scene.h: casos pequenos com pixels conferidos a mao e um fuzz contra um renderizador de
// referencia (tela inteira, de tras para a frente, sem dano nem oclusao).
#include "blend.h"
#include "scene.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint32_t mk(uint32_t b, uint32_t g, uint32_t r, uint32_t a) { return b | (g << 8) | (r << 16) | (a << 24); }
constexpr uint32_t kBlack = 0xFF000000u;
constexpr uint32_t kSentinel = 0xABABABABu;

struct Buf {
    uint32_t w, h;
    std::vector<uint32_t> p;
    Buf(uint32_t w_, uint32_t h_, uint32_t c) : w(w_), h(h_), p(size_t(w_) * h_, c) {}
    const uint8_t* ptr() const { return reinterpret_cast<const uint8_t*>(p.data()); }
    uint32_t stride() const { return w * 4; }
};
struct Screen {
    uint32_t w, h;
    std::vector<uint32_t> p;
    Screen(uint32_t w_, uint32_t h_) : w(w_), h(h_), p(size_t(w_) * h_, kSentinel) {}
    uint8_t* ptr() { return reinterpret_cast<uint8_t*>(p.data()); }
    uint32_t at(uint32_t x, uint32_t y) const { return p[size_t(y) * w + x]; }
};
static uint32_t compose(Scene& s, Screen& sc, Rect* out = nullptr, uint32_t* nout = nullptr) {
    Rect r[kDamageMax];
    const uint32_t n = s.compose(sc.ptr(), sc.w * 4, r);
    if (out) memcpy(out, r, sizeof r);
    if (nout) *nout = n;
    return n;
}

// ---- referencia: conta simples, canal a canal
static uint32_t ch(uint32_t p, int i) { return (p >> (8 * i)) & 255; }
static uint32_t ref_mul(uint32_t v, uint32_t m) { return (v * m + 127) / 255; }
static uint32_t ref_over(uint32_t s, uint32_t d) {
    uint32_t r = 0;
    for (int c = 0; c < 4; c++) {
        uint32_t v = ch(s, c) + ref_mul(ch(d, c), 255 - ch(s, 3));
        if (v > 255) v = 255;
        r |= v << (8 * c);
    }
    return r;
}
struct RefLayer {
    uint32_t id, band, seq;
    bool visible, opaque;
    const Buf* buf;
};
static std::vector<uint32_t> render_ref(const Scene& s, std::vector<RefLayer> ls, uint32_t W, uint32_t H) {
    std::vector<uint32_t> out(size_t(W) * H, kBlack);
    for (size_t i = 1; i < ls.size(); i++)  // ordem: faixa, depois chegada
        for (size_t j = i; j > 0; j--) {
            const RefLayer &a = ls[j - 1], &b = ls[j];
            if (a.band < b.band || (a.band == b.band && a.seq < b.seq)) break;
            std::swap(ls[j - 1], ls[j]);
        }
    for (const RefLayer& l : ls) {
        uint32_t op = 0;
        Rect b;
        if (!l.visible || !l.buf || !s.opacity_of(l.id, &op) || op == 0 || !s.bounds_of(l.id, &b)) continue;
        for (int32_t y = b.y0; y < b.y1; y++)
            for (int32_t x = b.x0; x < b.x1; x++) {
                if (x < 0 || y < 0 || x >= int32_t(W) || y >= int32_t(H)) continue;
                uint32_t px = l.buf->p[size_t(y - b.y0) * l.buf->w + size_t(x - b.x0)];
                if (l.opaque) px |= 0xFF000000u;
                uint32_t sc = 0;
                for (int c = 0; c < 4; c++) sc |= ref_mul(ch(px, c), op) << (8 * c);
                uint32_t& d = out[size_t(y) * W + size_t(x)];
                d = ref_over(sc, d);
            }
    }
    return out;
}

static uint32_t seed_ = 1;
static uint32_t rnd(uint32_t n) { seed_ = seed_ * 1664525u + 1013904223u; return (seed_ >> 8) % n; }
static uint32_t random_px(bool opaque) {
    const uint32_t a = opaque ? 255 : (rnd(3) == 0 ? 0 : (rnd(3) == 0 ? 255 : rnd(256)));
    return mk(rnd(a + 1), rnd(a + 1), rnd(a + 1), a);  // pre-multiplicado valido
}

static void test_draw_list() {
    static uint8_t px[64 * 64 * 4];
    static DrawItem items[kSceneLayers];
    Rect out[kDamageMax];
    Scene s(64, 64);
    s.create(1, 1, 1, kLayerOpaque);
    s.set_buffer(1, px, 64 * 4, 64, 64);
    const uint32_t n = s.draw_list(items);
    check("lista-gl: a camada com buffer novo vem inteira", n == 1 && items[0].changed.x1 == 64 && items[0].changed.y1 == 64);
    s.damage_layer(1, 2, 3, 4, 5);
    s.draw_list(items);
    check("lista-gl: depois, so a area do commit", items[0].changed.x0 == 2 && items[0].changed.y0 == 3 && items[0].changed.x1 == 6 && items[0].changed.y1 == 8);
    s.draw_list(items);
    check("lista-gl: sem commit, nada mudou", rect_empty(items[0].changed));
    check("lista-gl: as areas sujas saem uma vez", s.take_damage(out) > 0 && !s.has_damage());
}

int main() {
    test_draw_list();
    // dano
    {
        Damage d;
        d.add(Rect{0, 0, 0, 5});
        check("dano-vazio-nao-entra", d.count() == 0);
        d.add(Rect{0, 0, 10, 10});
        d.add(Rect{2, 2, 5, 5});
        check("dano-contido-some", d.count() == 1);
        d.add(Rect{20, 20, 30, 30});
        d.add(Rect{0, 0, 50, 50});
        check("dano-novo-cobre-os-antigos", d.count() == 1 && d.at(0).x1 == 50);
        Damage e;
        for (int i = 0; i < 20; i++) e.add(Rect{i * 100, 0, i * 100 + 10, 10});
        check("dano-nunca-passa-do-limite", e.count() <= kDamageMax && e.count() >= 1);
        bool all = true;  // tudo o que entrou continua coberto
        for (int i = 0; i < 20; i++) {
            bool cov = false;
            for (uint32_t k = 0; k < e.count(); k++) cov = cov || rect_has(e.at(k), Rect{i * 100, 0, i * 100 + 10, 10});
            all = all && cov;
        }
        check("dano-fundido-cobre-tudo-o-que-entrou", all);
        Damage f;  // funde os vizinhos, nao os distantes
        for (int i = 0; i < 8; i++) f.add(Rect{i * 1000, 0, i * 1000 + 10, 10});
        f.add(Rect{5, 0, 15, 10});  // perto do primeiro
        check("dano-funde-o-par-mais-barato", f.count() == 8 && [&] {
            for (uint32_t k = 0; k < f.count(); k++)
                if (f.at(k).x0 == 0 && f.at(k).x1 == 15) return true;
            return false;
        }());
    }
    // uma camada
    {
        Scene s(8, 6);
        Screen sc(8, 6);
        check("primeira-compose-pinta-a-tela-toda-de-preto", compose(s, sc) == 1 && sc.at(0, 0) == kBlack && sc.at(7, 5) == kBlack);
        check("sem-dano-nao-mexe", [&] {
            sc.p[10] = kSentinel;
            const bool r = compose(s, sc) == 0 && sc.p[10] == kSentinel;
            sc.p[10] = kBlack;
            return r;
        }());
        check("cria", s.create(1, 10000, 300, kLayerOpaque) && !s.create(1, 10000, 300, 0) && s.exists(1) && s.count() == 1);
        Buf b(4, 3, mk(10, 20, 30, 255));
        check("buffer-invalido-recusado", !s.set_buffer(1, b.ptr(), 8, 4, 3) && !s.set_buffer(1, b.ptr(), 16, 0, 3) && !s.set_buffer(99, b.ptr(), 16, 4, 3));
        check("sem-buffer-nao-desenha", compose(s, sc) == 0);
        check("set-buffer", s.set_buffer(1, b.ptr(), b.stride(), 4, 3) && s.move(1, 2, 1));
        Rect r[kDamageMax];
        uint32_t n = 0;
        compose(s, sc, r, &n);
        check("opaca-desenha-so-onde-esta", sc.at(2, 1) == mk(10, 20, 30, 255) && sc.at(5, 3) == mk(10, 20, 30, 255) && sc.at(1, 1) == kBlack &&
                                              sc.at(6, 1) == kBlack && sc.at(2, 4) == kBlack && sc.at(2, 0) == kBlack);
        check("so-as-areas-sujas-sao-refeitas", n >= 1 && s.last_drawn() >= 1);
        // mover suja a area antiga e a nova, e so elas
        std::fill(sc.p.begin(), sc.p.end(), kSentinel);
        s.move(1, 3, 2);
        compose(s, sc, r, &n);
        check("mover-repinta-antiga-e-nova", sc.at(2, 1) == kBlack && sc.at(3, 2) == mk(10, 20, 30, 255) && sc.at(6, 4) == mk(10, 20, 30, 255));
        check("mover-nao-toca-o-resto", sc.at(0, 5) == kSentinel && sc.at(7, 0) == kSentinel && sc.at(0, 0) == kSentinel);
        check("move-para-o-mesmo-lugar-nao-suja", s.move(1, 3, 2) && !s.has_damage());
        // fora da tela
        s.move(1, -2, -1);
        s.damage_all();
        compose(s, sc);
        check("recorte-no-canto-negativo", sc.at(0, 0) == mk(10, 20, 30, 255) && sc.at(1, 1) == mk(10, 20, 30, 255) && sc.at(2, 0) == kBlack);
        s.move(1, 7, 5);
        s.damage_all();
        compose(s, sc);
        check("recorte-no-canto-positivo", sc.at(7, 5) == mk(10, 20, 30, 255) && sc.at(6, 5) == kBlack);
        s.move(1, 100, 100);
        compose(s, sc);
        check("toda-fora-da-tela-nao-quebra", sc.at(7, 5) == kBlack);
        s.destroy(1);
        check("destroy-e-some", !s.exists(1) && s.count() == 0);
    }
    // transparencia, opacidade, oclusao, faixas
    {
        Scene s(4, 4);
        Screen sc(4, 4);
        Buf bg(4, 4, mk(0, 0, 255, 255)), half(2, 2, mk(128, 128, 128, 128));
        s.create(1, 1, 100, kLayerOpaque);
        s.create(2, 10000, 300, 0);
        s.set_buffer(1, bg.ptr(), bg.stride(), 4, 4);
        s.set_buffer(2, half.ptr(), half.stride(), 2, 2);
        s.move(2, 1, 1);
        compose(s, sc);
        check("meio-branco-sobre-vermelho", sc.at(1, 1) == px::over(mk(128, 128, 128, 128), mk(0, 0, 255, 255)) && sc.at(0, 0) == mk(0, 0, 255, 255));
        s.set_opacity(2, 128);
        compose(s, sc);
        check("opacidade-multiplica", sc.at(1, 1) == px::over(px::scale(mk(128, 128, 128, 128), 128), mk(0, 0, 255, 255)));
        s.set_opacity(2, 0);
        compose(s, sc);
        check("opacidade-0-some", sc.at(1, 1) == mk(0, 0, 255, 255));
        check("opacidade-fora-da-faixa-recusada", !s.set_opacity(2, 256) && !s.set_scale(2, 0) && !s.set_scale(2, 10001));
        s.set_opacity(2, 255);
        compose(s, sc);
        check("opacidade-0-volta-a-aparecer", sc.at(1, 1) == px::over(mk(128, 128, 128, 128), mk(0, 0, 255, 255)));
        s.set_visible(2, false);
        compose(s, sc);
        check("invisivel-some", sc.at(1, 1) == mk(0, 0, 255, 255));
        s.set_visible(2, true);
        compose(s, sc);
        check("visivel-volta", sc.at(1, 1) != mk(0, 0, 255, 255));
        // oclusao: uma opaca cobrindo a tela inteira esconde o que esta abaixo, que nem e desenhado
        Buf top(4, 4, mk(1, 2, 3, 255));
        s.create(3, 10001, 300, kLayerOpaque);
        s.set_buffer(3, top.ptr(), top.stride(), 4, 4);
        compose(s, sc);
        check("opaca-cobrindo-tudo-vence", sc.at(1, 1) == mk(1, 2, 3, 255) && sc.at(3, 3) == mk(1, 2, 3, 255));
        s.damage_all();
        compose(s, sc);
        check("oclusao-nao-desenha-as-de-baixo", s.last_drawn() == 1);
        // a nao opaca em cima NAO esconde nada
        s.create(4, 10002, 400, 0);
        s.set_buffer(4, half.ptr(), half.stride(), 2, 2);
        s.damage_all();
        compose(s, sc);
        check("nao-opaca-em-cima-desenha-as-duas", s.last_drawn() == 2);
        // opaca com opacidade < 255 nao oclui
        s.destroy(4);
        s.set_opacity(3, 200);
        s.damage_all();
        compose(s, sc);
        check("opaca-com-opacidade-nao-oclui", s.last_drawn() == 3);
        s.set_opacity(3, 255);
        // faixa: a camada 1 (faixa 100) esta atras mesmo tendo sido criada antes; a 2 e a 3 ficam na 300
        s.set_band(1, 900);
        s.damage_all();
        compose(s, sc);
        check("faixa-maior-fica-na-frente", sc.at(0, 0) == mk(0, 0, 255, 255));
        s.set_band(1, 100);
        s.raise(2);
        s.damage_all();
        compose(s, sc);
        check("raise-leva-para-a-frente-da-faixa", sc.at(1, 1) != mk(1, 2, 3, 255) || s.last_drawn() >= 2);
    }
    // XRGB: camada opaca com alfa lixo no buffer
    {
        Scene s(2, 2);
        Screen sc(2, 2);
        Buf junk(2, 2, mk(5, 6, 7, 0));
        s.create(1, 1, 300, kLayerOpaque);
        s.set_buffer(1, junk.ptr(), junk.stride(), 2, 2);
        compose(s, sc);
        check("opaca-ignora-o-alfa-do-buffer", sc.at(0, 0) == mk(5, 6, 7, 255));
        s.set_opacity(1, 100);
        compose(s, sc);
        check("opaca-translucida-usa-alfa-255", sc.at(0, 0) == px::over(px::scale(mk(5, 6, 7, 255), 100), kBlack));
        Buf red(2, 2, mk(0, 0, 200, 255));  // com fundo que nao e preto o alfa da origem pesa na conta
        s.create(2, 1, 100, kLayerOpaque);
        s.set_buffer(2, red.ptr(), red.stride(), 2, 2);
        s.damage_all();
        compose(s, sc);
        check("opaca-translucida-sobre-fundo-colorido", sc.at(0, 0) == px::over(px::scale(mk(5, 6, 7, 255), 100), mk(0, 0, 200, 255)));
    }
    // dano do buffer
    {
        Scene s(8, 8);
        Screen sc(8, 8);
        Buf b(4, 4, mk(9, 9, 9, 255));
        s.create(1, 1, 300, kLayerOpaque);
        s.set_buffer(1, b.ptr(), b.stride(), 4, 4);
        s.move(1, 2, 2);
        compose(s, sc);
        b.p[1 * 4 + 1] = mk(50, 60, 70, 255);  // pixel (1,1) do buffer = tela (3,3)
        b.p[3 * 4 + 3] = mk(80, 80, 80, 255);  // (3,3) = tela (5,5), fora do dano
        s.damage_layer(1, 1, 1, 1, 1);
        Rect r[kDamageMax];
        uint32_t n = 0;
        compose(s, sc, r, &n);
        check("dano-de-buffer-vira-dano-de-tela", n == 1 && r[0].x0 == 3 && r[0].y0 == 3 && r[0].x1 == 4 && r[0].y1 == 4);
        check("so-o-sujo-foi-refeito", sc.at(3, 3) == mk(50, 60, 70, 255) && sc.at(5, 5) == mk(9, 9, 9, 255));
        s.damage_layer(1, -5, -5, 3, 3);
        check("dano-fora-do-buffer-nao-suja", !s.has_damage());
        s.damage_layer(1, 3, 3, 100, 100);
        compose(s, sc, r, &n);
        check("dano-grande-e-recortado-ao-buffer", n == 1 && r[0].x1 == 6 && r[0].y1 == 6 && sc.at(5, 5) == mk(80, 80, 80, 255));
        check("damage-layer-de-id-que-nao-existe", !s.damage_layer(77, 0, 0, 1, 1));
    }
    // swap_buffer: so a area suja, com o stride novo
    {
        Scene s(8, 8);
        Screen sc(8, 8);
        Buf a(4, 4, mk(9, 9, 9, 255));
        s.create(1, 1, 300, kLayerOpaque);
        s.set_buffer(1, a.ptr(), a.stride(), 4, 4);
        compose(s, sc);
        // outro buffer do mesmo tamanho, com stride maior (linhas de 8 pixels, so 4 usados)
        std::vector<uint32_t> wide(8 * 4, mk(0, 0, 0, 255));
        wide[1 * 8 + 1] = mk(50, 60, 70, 255);
        wide[2 * 8 + 3] = mk(80, 80, 80, 255);  // fora do dano
        check("swap-troca-o-buffer-e-suja-so-o-dano", s.swap_buffer(1, reinterpret_cast<const uint8_t*>(wide.data()), 32, 4, 4, Rect{1, 1, 2, 2}, false));
        Rect r[kDamageMax];
        uint32_t n = 0;
        compose(s, sc, r, &n);
        check("swap-refaz-so-a-area", n == 1 && r[0].x0 == 1 && r[0].x1 == 2 && sc.at(1, 1) == mk(50, 60, 70, 255) && sc.at(3, 2) == mk(9, 9, 9, 255));
        s.damage_layer(1, 0, 0, 4, 4);
        compose(s, sc);
        check("swap-usa-o-stride-novo", sc.at(3, 2) == mk(80, 80, 80, 255) && sc.at(0, 3) == mk(0, 0, 0, 255));
        Buf bigger(6, 4, mk(1, 1, 1, 255));
        check("swap-de-tamanho-diferente-troca-inteiro", s.swap_buffer(1, bigger.ptr(), bigger.stride(), 6, 4, Rect{0, 0, 1, 1}, false));
        compose(s, sc);
        check("swap-de-tamanho-diferente-pinta-tudo", sc.at(5, 3) == mk(1, 1, 1, 255));
        Buf same(6, 4, mk(2, 2, 2, 255));
        s.swap_buffer(1, same.ptr(), same.stride(), 6, 4, Rect{0, 0, 1, 1}, true);
        compose(s, sc);
        check("swap-full-troca-inteiro", sc.at(5, 3) == mk(2, 2, 2, 255));
        check("swap-com-stride-pequeno-recusado", !s.swap_buffer(1, same.ptr(), 8, 6, 4, Rect{0, 0, 1, 1}, false) && !s.swap_buffer(9, same.ptr(), 24, 6, 4, Rect{0, 0, 1, 1}, false));
    }
    // animacao
    {
        Scene s(100, 10);
        Screen sc(100, 10);
        Buf b(4, 4, mk(1, 1, 1, 255));
        s.create(1, 1, 300, kLayerOpaque);
        s.set_buffer(1, b.ptr(), b.stride(), 4, 4);
        const uint64_t ms = 1000000ull;
        check("animar-id-ou-propriedade-ruins", !s.animate(9, 1, 0, 0, 10, Curve::Linear, 0) && !s.animate(1, 0, 0, 0, 10, Curve::Linear, 0) &&
                                                  !s.animate(1, 4, 0, 0, 10, Curve::Linear, 0) && !s.animate(1, 2, 256, 0, 10, Curve::Linear, 0) &&
                                                  !s.animate(1, 3, 0, 0, 10, Curve::Linear, 0));
        check("animar-posicao", s.animate(1, kPropPosition, 80, 4, 100, Curve::Linear, 1000 * ms) && s.animating());
        s.advance(1000 * ms);
        int32_t x, y;
        s.pos_of(1, &x, &y);
        check("t0-fica-onde-estava", x == 0 && y == 0);
        s.advance(1050 * ms);
        s.pos_of(1, &x, &y);
        check("linear-no-meio", x == 40 && y == 2);
        s.advance(1100 * ms);
        s.pos_of(1, &x, &y);
        check("termina-exato-e-para", x == 80 && y == 4 && !s.animating());
        s.advance(5000 * ms);
        s.pos_of(1, &x, &y);
        check("depois-do-fim-nada-muda", x == 80 && y == 4);
        s.animate(1, kPropPosition, 0, 0, 100, Curve::EaseInOut, 2000 * ms);
        s.advance(2025 * ms);
        s.pos_of(1, &x, &y);
        const int32_t q1 = x;
        s.advance(2050 * ms);
        s.pos_of(1, &x, &y);
        check("ease-comeca-devagar-e-passa-pelo-meio", q1 < 80 && q1 > 64 && x == 40);
        s.advance(2100 * ms);
        check("ease-termina", [&] { int32_t a, b2; s.pos_of(1, &a, &b2); return a == 0 && b2 == 0; }());
        // opacidade e escala
        s.animate(1, kPropOpacity, 0, 0, 100, Curve::Linear, 3000 * ms);
        s.advance(3050 * ms);
        uint32_t o = 0;
        s.opacity_of(1, &o);
        check("opacidade-anima", o == 128 || o == 127);
        s.advance(3100 * ms);
        s.opacity_of(1, &o);
        check("opacidade-chega-a-0", o == 0);
        s.animate(1, kPropScale, 2000, 0, 100, Curve::Linear, 4000 * ms);
        s.advance(4050 * ms);
        uint32_t sl = 0;
        s.scale_of(1, &sl);
        check("escala-anima", sl == 1500);
        // nova animacao da mesma propriedade substitui a anterior e parte do valor de agora
        s.animate(1, kPropScale, 1000, 0, 100, Curve::Linear, 4050 * ms);
        s.advance(4100 * ms);
        s.scale_of(1, &sl);
        check("substitui-e-parte-do-valor-atual", sl == 1250);
        s.advance(4150 * ms);
        s.scale_of(1, &sl);
        check("substituida-termina-no-novo-alvo", sl == 1000 && !s.animating());
        check("dur-0-aplica-na-hora", s.animate(1, kPropPosition, 7, 3, 0, Curve::Linear, 0) && [&] { int32_t a, b2; s.pos_of(1, &a, &b2); return a == 7 && b2 == 3; }());
        s.animate(1, kPropPosition, 7, 3, 50, Curve::Linear, 0);
        check("animar-para-onde-ja-esta-nao-liga", !s.animating());
        s.animate(1, kPropPosition, 50, 3, 50, Curve::Linear, 0);
        s.destroy(1);
        check("destruir-com-animacao-desliga", !s.animating());
    }
    // escala
    {
        Scene s(40, 40);
        Screen sc(40, 40);
        Buf solid(4, 4, mk(30, 60, 90, 255));
        s.create(1, 1, 300, kLayerOpaque);
        s.set_buffer(1, solid.ptr(), solid.stride(), 4, 4);
        s.move(1, 10, 10);
        s.set_scale(1, 2000);
        Rect b;
        s.bounds_of(1, &b);
        check("escala-2x-centrada", b.x0 == 8 && b.y0 == 8 && b.x1 == 16 && b.y1 == 16);
        compose(s, sc);
        check("cor-uniforme-continua-uniforme", sc.at(8, 8) == mk(30, 60, 90, 255) && sc.at(15, 15) == mk(30, 60, 90, 255) && sc.at(7, 7) == kBlack && sc.at(16, 16) == kBlack);
        // 2x2 xadrez ampliado: os cantos mantem a cor, o centro e mistura
        Buf chk(2, 2, 0);
        chk.p[0] = mk(0, 0, 0, 255);
        chk.p[1] = mk(255, 255, 255, 255);
        chk.p[2] = mk(255, 255, 255, 255);
        chk.p[3] = mk(0, 0, 0, 255);
        s.set_buffer(1, chk.ptr(), chk.stride(), 2, 2);
        s.set_scale(1, 4000);
        s.bounds_of(1, &b);
        compose(s, sc);
        check("escala-bilinear-canto-puro", sc.at(uint32_t(b.x0), uint32_t(b.y0)) == mk(0, 0, 0, 255) && sc.at(uint32_t(b.x1 - 1), uint32_t(b.y0)) == mk(255, 255, 255, 255));
        const uint32_t mid = sc.at(uint32_t(b.x0 + 2), uint32_t(b.y0));
        check("escala-bilinear-mistura-no-meio", ch(mid, 0) > 0 && ch(mid, 0) < 255);
        bool mono = true;  // ao longo da primeira linha o valor so cresce ate o meio
        for (int32_t x = b.x0 + 1; x <= b.x0 + 3; x++) mono = mono && ch(sc.at(uint32_t(x), uint32_t(b.y0)), 0) >= ch(sc.at(uint32_t(x - 1), uint32_t(b.y0)), 0);
        check("escala-bilinear-monotona", mono);
        {  // com escala, dano de uma area do buffer suja a camada toda
            Buf blue(2, 2, mk(255, 0, 0, 255));
            s.set_buffer(1, blue.ptr(), blue.stride(), 2, 2);
            compose(s, sc);
            std::fill(blue.p.begin(), blue.p.end(), mk(0, 255, 0, 255));
            s.damage_layer(1, 0, 0, 1, 1);
            compose(s, sc);
            s.bounds_of(1, &b);
            check("escala-dano-parcial-suja-a-camada-toda", sc.at(uint32_t(b.x1 - 1), uint32_t(b.y1 - 1)) == mk(0, 255, 0, 255) && sc.at(uint32_t(b.x0), uint32_t(b.y0)) == mk(0, 255, 0, 255));
            s.set_buffer(1, chk.ptr(), chk.stride(), 2, 2);
        }
        s.set_scale(1, 1);
        s.bounds_of(1, &b);
        compose(s, sc);
        check("escala-minima-ainda-tem-1-pixel", b.x1 - b.x0 == 1 && b.y1 - b.y0 == 1);
        s.set_scale(1, 10000);
        s.move(1, 0, 0);
        compose(s, sc);
        check("escala-gigante-recorta-sem-quebrar", true);
        s.set_scale(1, 500);
        s.set_opacity(1, 128);
        compose(s, sc);
        check("escala-com-opacidade-nao-quebra", true);
    }
    // copy_rects
    {
        Screen back(8, 4), fb(10, 4);  // fb com stride maior
        for (size_t i = 0; i < back.p.size(); i++) back.p[i] = uint32_t(i);
        std::fill(fb.p.begin(), fb.p.end(), 0u);
        Rect r[2] = {{1, 1, 3, 3}, {0, 0, 0, 0}};
        copy_rects(back.ptr(), 8 * 4, fb.ptr(), 10 * 4, r, 2);
        check("copia-so-o-retangulo", fb.p[1 * 10 + 1] == back.p[1 * 8 + 1] && fb.p[2 * 10 + 2] == back.p[2 * 8 + 2] && fb.p[1 * 10 + 3] == 0 &&
                                        fb.p[0] == 0 && fb.p[3 * 10 + 1] == 0 && fb.p[1 * 10] == 0);
    }
    // fuzz contra a referencia
    {
        const uint32_t W = 40, H = 30;
        bool all_ok = true;
        uint32_t checks = 0, frames_drawn = 0;
        for (int round = 0; round < 40 && all_ok; round++) {
            seed_ = 1000 + uint32_t(round);
            Scene s(W, H);
            Screen sc(W, H);
            struct L {
                uint32_t id, band, seq;
                bool visible, opaque, alive;
                Buf buf;
            };
            std::vector<L> ls;
            uint32_t next_id = 1, seq = 0;
            uint64_t now = 0;
            compose(s, sc);
            for (int step = 0; step < 150 && all_ok; step++) {
                const uint32_t op = rnd(11);
                if (op == 0 && ls.size() < 7) {
                    const bool opaque = rnd(3) == 0;
                    const uint32_t band = 100 * (1 + rnd(4));
                    const uint32_t w = 1 + rnd(30), h = 1 + rnd(25);
                    L l{next_id++, band, ++seq, true, opaque, true, Buf(w, h, 0)};
                    for (auto& p : l.buf.p) p = random_px(opaque);
                    s.create(l.id, 10000 + l.id, band, opaque ? uint32_t(kLayerOpaque) : 0u);
                    ls.push_back(l);
                    s.set_buffer(l.id, ls.back().buf.ptr(), ls.back().buf.stride(), w, h);
                    s.move(l.id, int32_t(rnd(50)) - 10, int32_t(rnd(40)) - 8);
                } else if (!ls.empty()) {
                    L& l = ls[rnd(uint32_t(ls.size()))];
                    switch (op) {
                    case 1: s.move(l.id, int32_t(rnd(60)) - 20, int32_t(rnd(50)) - 15); break;
                    case 2: s.set_opacity(l.id, rnd(4) == 0 ? 255 : rnd(256)); break;
                    case 3: l.visible = !l.visible; s.set_visible(l.id, l.visible); break;
                    case 4: l.seq = ++seq; s.raise(l.id); break;
                    case 5: {
                        const uint32_t nb = 100 * (1 + rnd(4));
                        if (nb != l.band) l.seq = ++seq;  // a mesma faixa nao muda a ordem
                        l.band = nb;
                        s.set_band(l.id, nb);
                        break;
                    }
                    case 6: {  // o app desenha numa area e avisa
                        const uint32_t x = rnd(l.buf.w), y = rnd(l.buf.h), w = 1 + rnd(l.buf.w - x), h = 1 + rnd(l.buf.h - y);
                        for (uint32_t j = y; j < y + h; j++)
                            for (uint32_t i = x; i < x + w; i++) l.buf.p[size_t(j) * l.buf.w + i] = random_px(l.opaque);
                        s.damage_layer(l.id, int32_t(x), int32_t(y), w, h);
                        break;
                    }
                    case 7: {  // troca de buffer (tamanho novo)
                        const uint32_t w = 1 + rnd(30), h = 1 + rnd(25);
                        l.buf = Buf(w, h, 0);
                        for (auto& p : l.buf.p) p = random_px(l.opaque);
                        s.set_buffer(l.id, l.buf.ptr(), l.buf.stride(), w, h);
                        break;
                    }
                    case 8: s.animate(l.id, 1 + rnd(2), int32_t(rnd(200)), int32_t(rnd(100)) - 20, 10 + rnd(100), rnd(2) ? Curve::Linear : Curve::EaseInOut, now); break;
                    case 9: now += uint64_t(rnd(60)) * 1000000ull; s.advance(now); break;
                    case 10:
                        s.destroy(l.id);
                        l.alive = false;
                        break;
                    }
                    for (size_t k = 0; k < ls.size();)
                        if (!ls[k].alive) ls.erase(ls.begin() + long(k));
                        else k++;
                }
                if (rnd(2) == 0) {
                    compose(s, sc);
                    std::vector<RefLayer> rl;
                    for (L& l : ls) rl.push_back(RefLayer{l.id, l.band, l.seq, l.visible, l.opaque, &l.buf});
                    const std::vector<uint32_t> want = render_ref(s, rl, W, H);
                    checks++;
                    frames_drawn += s.last_drawn() > 0;
                    if (want != sc.p) {
                        all_ok = false;
                        printf("  fuzz: divergiu na rodada %d passo %d (op %u)\n", round, step, op);
                        for (size_t k = 0; k < want.size(); k++)
                            if (want[k] != sc.p[k]) {
                                printf("  pixel (%zu,%zu) obtido %08x esperado %08x\n", k % W, k / W, sc.p[k], want[k]);
                                break;
                            }
                        for (L& l : ls) {
                            Rect b;
                            uint32_t o = 0;
                            s.bounds_of(l.id, &b);
                            s.opacity_of(l.id, &o);
                            printf("  camada %u faixa %u seq %u vis %d opaca %d op %u [%d %d %d %d]\n", l.id, l.band, l.seq, l.visible, l.opaque, o, b.x0, b.y0, b.x1, b.y1);
                        }
                    }
                }
            }
        }
        check("fuzz-incremental-igual-a-referencia", all_ok && checks > 2000 && frames_drawn > 500);
    }
    // entrada: teste de acerto
    {
        static uint32_t px_a[100 * 100], px_b[20 * 20];
        Scene s(100, 100);
        uint32_t id = 0;
        int32_t lx = -9, ly = -9;
        check("hit-sem-camada", !s.hit(5, 5, &id, &lx, &ly) && !s.top_visible(300, &id));
        s.create(1, 10000, 300, kLayerOpaque);
        check("hit-camada-sem-buffer-nao-recebe", !s.hit(5, 5, &id, &lx, &ly) && !s.touchable(1));
        s.set_buffer(1, reinterpret_cast<const uint8_t*>(px_a), 400, 100, 100);
        s.set_visible(1, true);
        check("hit-camada-cheia", s.hit(5, 7, &id, &lx, &ly) && id == 1 && lx == 5 && ly == 7 && s.touchable(1));
        check("hit-borda-direita-fora", !s.hit(100, 5, &id, &lx, &ly) && !s.hit(5, 100, &id, &lx, &ly) && !s.hit(-1, 5, &id, &lx, &ly) && !s.hit(5, -1, &id, &lx, &ly));
        check("hit-ultimo-pixel", s.hit(99, 99, &id, &lx, &ly) && lx == 99 && ly == 99);
        s.create(2, 10001, 300, 0);
        s.set_buffer(2, reinterpret_cast<const uint8_t*>(px_b), 80, 20, 20);
        s.set_visible(2, true);
        s.move(2, 30, 40);
        check("hit-a-de-cima-ganha", s.hit(35, 45, &id, &lx, &ly) && id == 2 && lx == 5 && ly == 5);
        check("hit-fora-da-de-cima-cai-na-de-baixo", s.hit(29, 45, &id, &lx, &ly) && id == 1 && s.hit(50, 45, &id, &lx, &ly) && id == 1 && s.hit(35, 60, &id, &lx, &ly) && id == 1);
        check("hit-limites-da-de-cima", s.hit(30, 40, &id, &lx, &ly) && id == 2 && lx == 0 && ly == 0 && s.hit(49, 59, &id, &lx, &ly) && id == 2 && lx == 19 && ly == 19);
        s.set_opacity(2, 0);
        check("hit-opacidade-zero-passa-para-baixo", s.hit(35, 45, &id, &lx, &ly) && id == 1 && !s.touchable(2));
        s.set_opacity(2, 255);
        s.set_visible(2, false);
        check("hit-invisivel-passa-para-baixo", s.hit(35, 45, &id, &lx, &ly) && id == 1 && !s.touchable(2));
        s.set_visible(2, true);
        s.raise(1);
        check("hit-raise-muda-quem-ganha", s.hit(35, 45, &id, &lx, &ly) && id == 1);
        s.raise(2);
        s.create(3, 1007, 500, 0);  // faixa de sistema: sempre na frente
        s.set_buffer(3, reinterpret_cast<const uint8_t*>(px_b), 80, 20, 20);
        s.set_visible(3, true);
        s.move(3, 30, 40);
        check("hit-faixa-maior-ganha", s.hit(35, 45, &id, &lx, &ly) && id == 3);
        check("top-visible-por-faixa", s.top_visible(300, &id) && id == 2 && s.top_visible(500, &id) && id == 3 && !s.top_visible(200, &id));
        s.set_visible(3, false);
        check("top-visible-ignora-invisivel", !s.top_visible(500, &id));
        // to_local vale fora da camada e acompanha a posicao
        check("to-local-fora-da-camada", s.to_local(2, 2, 90, &lx, &ly) && lx == -28 && ly == 50 && !s.to_local(77, 1, 1, &lx, &ly));
        // escala: a camada de 20x20 a 200% (40x40, centrada na posicao antiga): 20..60 x 30..70
        s.set_scale(2, 2000);
        check("hit-com-escala", s.hit(21, 31, &id, &lx, &ly) && id == 2 && lx == 0 && ly == 0 && s.hit(59, 69, &id, &lx, &ly) && id == 2 && lx == 19 && ly == 19 &&
                                    s.hit(40, 50, &id, &lx, &ly) && id == 2 && lx == 10 && ly == 10);
        check("hit-com-escala-fora-do-novo-contorno", s.hit(19, 31, &id, &lx, &ly) && id == 1 && s.hit(60, 50, &id, &lx, &ly) && id == 1);
        // camada que nao e quadrada, com escala: 40x20 a 200% fica 80x40 e a posicao local acompanha cada eixo
        static uint32_t px_c[40 * 20];
        s.create(4, 10002, 300, 0);
        s.set_buffer(4, reinterpret_cast<const uint8_t*>(px_c), 160, 40, 20);
        s.set_visible(4, true);
        s.move(4, 0, 0);
        s.set_scale(4, 2000);
        s.raise(4);
        Rect bb;
        s.bounds_of(4, &bb);
        check("hit-camada-retangular-com-escala", s.hit(bb.x0 + 40, bb.y0 + 20, &id, &lx, &ly) && id == 4 && lx == 20 && ly == 10 &&
                                                       s.hit(bb.x0 + 79, bb.y0 + 39, &id, &lx, &ly) && id == 4 && lx == 39 && ly == 19 &&
                                                       s.to_local(4, bb.x0 + 80, bb.y0 + 40, &lx, &ly) && lx == 40 && ly == 20);
        s.destroy(2);
        check("hit-camada-destruida", s.hit(35, 45, &id, &lx, &ly) && id == 1 && !s.touchable(2));
    }
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
