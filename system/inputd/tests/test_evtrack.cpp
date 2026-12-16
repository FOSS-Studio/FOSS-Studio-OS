// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A traducao de eventos do kernel para toques e teclas, sem dispositivo nenhum: so sequencias de
// (tipo, codigo, valor) entregues ao Tracker.
#include "evtrack.h"
#include "msg.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

struct Rec : TouchSink {
    struct E {
        bool key;
        uint32_t a, b, x, y;
        uint64_t t;
    };
    std::vector<E> v;
    void touch(uint32_t id, uint32_t phase, uint32_t nx, uint32_t ny, uint64_t t) override { v.push_back(E{false, id, phase, nx, ny, t}); }
    void key(uint32_t code, uint32_t state, uint64_t t) override { v.push_back(E{true, code, state, 0, 0, t}); }
    bool is(size_t i, uint32_t id, uint32_t phase, uint32_t x, uint32_t y) const { return i < v.size() && !v[i].key && v[i].a == id && v[i].b == phase && v[i].x == x && v[i].y == y; }
    bool is_key(size_t i, uint32_t code, uint32_t state) const { return i < v.size() && v[i].key && v[i].a == code && v[i].b == state; }
};

using namespace evc;
static const uint16_t SLOT = ABS_MT_SLOT, TID = ABS_MT_TRACKING_ID, MX = ABS_MT_POSITION_X, MY = ABS_MT_POSITION_Y;

static DevCaps mt_caps(int32_t xmax = 1000, int32_t ymax = 2000) {
    DevCaps c;
    c.mt = true;
    c.x = AbsRange{0, xmax};
    c.y = AbsRange{0, ymax};
    return c;
}
static DevCaps st_caps() {
    DevCaps c;
    c.st = true;
    c.x = AbsRange{0, 32767};
    c.y = AbsRange{0, 32767};
    return c;
}
static void syn(Tracker& t, uint64_t ts) { t.feed(EV_SYN, SYN_REPORT, 0, ts); }
static void abs_(Tracker& t, uint16_t c, int32_t v) { t.feed(EV_ABS, c, v, 0); }

static void set_bit(uint8_t* b, unsigned i) { b[i / 8] |= uint8_t(1u << (i % 8)); }

int main() {
    // ---- classificacao ----
    {
        uint8_t ev[8] = {0}, key[96] = {0}, ab[8] = {0};
        EvBits b{ev, sizeof ev, key, sizeof key, ab, sizeof ab};
        DevCaps c = classify(b);
        check("classify-vazio", !c.keyboard && !c.mt && !c.st && !c.touch());
        set_bit(ev, EV_KEY);
        set_bit(key, KEY_A);
        c = classify(b);
        check("classify-teclado-por-A", c.keyboard && !c.touch());
        memset(key, 0, sizeof key);
        set_bit(key, KEY_ENTER);
        check("classify-teclado-por-enter", classify(b).keyboard);
        memset(key, 0, sizeof key);
        set_bit(key, KEY_ESC);
        check("classify-teclado-por-esc", classify(b).keyboard);
        memset(key, 0, sizeof key);
        set_bit(key, 116);  // KEY_POWER: botao de energia nao e teclado
        check("classify-botao-de-energia-nao-e-teclado", !classify(b).keyboard);
        set_bit(ev, EV_ABS);
        set_bit(ab, ABS_MT_SLOT);
        set_bit(ab, ABS_MT_POSITION_X);
        check("classify-mt-sem-y-nao-vale", !classify(b).mt);
        set_bit(ab, ABS_MT_POSITION_Y);
        c = classify(b);
        check("classify-mt", c.mt && !c.st && c.touch());
        memset(ab, 0, sizeof ab);
        set_bit(ab, ABS_MT_POSITION_X);
        set_bit(ab, ABS_MT_POSITION_Y);
        check("classify-mt-protocolo-a-sem-slot-nao-vale", !classify(b).mt);
        memset(ab, 0, sizeof ab);
        set_bit(ab, ABS_X);
        set_bit(ab, ABS_Y);
        check("classify-abs-sem-botao-nao-e-toque", !classify(b).st);
        set_bit(key, BTN_LEFT);
        c = classify(b);
        check("classify-ponteiro-absoluto-por-btn-left", c.st && !c.mt);
        memset(key, 0, sizeof key);
        set_bit(key, BTN_TOUCH);
        check("classify-ponteiro-absoluto-por-btn-touch", classify(b).st);
        set_bit(ab, ABS_MT_SLOT);
        set_bit(ab, ABS_MT_POSITION_X);
        set_bit(ab, ABS_MT_POSITION_Y);
        c = classify(b);
        check("classify-mt-ganha-do-ponteiro", c.mt && !c.st);
        check("classify-sem-ev-abs-nada", [&] { uint8_t e2[8] = {0}; set_bit(e2, EV_KEY); return !classify(EvBits{e2, sizeof e2, key, sizeof key, ab, sizeof ab}).st; }());
        check("bit-fora-do-vetor", !bit_set(ev, sizeof ev, 64) && !bit_set(nullptr, 0, 0) && bit_set(ev, sizeof ev, EV_ABS));
    }

    // ---- normalizacao ----
    {
        const AbsRange r{0, 1000};
        check("norm-extremos", normalize_axis(0, r) == 0 && normalize_axis(1000, r) == 65535);
        check("norm-meio", normalize_axis(500, r) == 32767);
        check("norm-fora-fica-no-limite", normalize_axis(-5, r) == 0 && normalize_axis(1005, r) == 65535);
        const AbsRange o{100, 200};
        check("norm-com-minimo", normalize_axis(100, o) == 0 && normalize_axis(150, o) == 32767 && normalize_axis(200, o) == 65535);
        check("norm-intervalo-vazio", normalize_axis(5, AbsRange{3, 3}) == 0 && normalize_axis(5, AbsRange{9, 3}) == 0);
        check("norm-intervalo-negativo", normalize_axis(0, AbsRange{-100, 100}) == 32767);
        check("norm-intervalo-grande-sem-estouro", normalize_axis(INT32_MAX - 1, AbsRange{INT32_MIN, INT32_MAX}) == 65534 && normalize_axis(0, AbsRange{INT32_MIN, INT32_MAX}) == 32767);
    }

    // ---- ids ----
    {
        IdPool p;
        int a = p.alloc(0, 0), b = p.alloc(0, 1), c = p.alloc(1, 0);
        check("ids-do-menor-para-o-maior", a == 0 && b == 1 && c == 2 && p.in_use() == 3);
        p.release(1);
        check("id-liberado-e-reusado", p.alloc(2, 5) == 1 && p.in_use() == 3);
        p.release_owner(0);
        check("release-owner", p.in_use() == 2 && p.alloc(3, 0) == 0);
        IdPool q;
        for (int i = 0; i < 10; i++) q.alloc(0, i);
        check("onze-dedos-nao-cabem", q.alloc(1, 0) == -1 && q.in_use() == 10);
        q.release(-1);
        q.release(10);
        q.release(99);
        check("release-fora-da-faixa-nao-faz-nada", q.in_use() == 10);
    }

    // ---- multitoque protocolo B ----
    {
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, SLOT, 0);
        abs_(t, TID, 7);
        abs_(t, MX, 500);
        abs_(t, MY, 1000);
        check("nada-antes-do-syn", r.v.empty());
        syn(t, 100);
        check("down-na-posicao-normalizada", r.v.size() == 1 && r.is(0, 0, kTouchDown, 32767, 32767) && r.v[0].t == 100 && t.active() == 1);
        abs_(t, MX, 1000);
        syn(t, 200);
        check("move-so-do-eixo-que-mudou", r.v.size() == 2 && r.is(1, 0, kTouchMove, 65535, 32767) && r.v[1].t == 200);
        syn(t, 300);
        check("syn-sem-mudanca-nao-gera-nada", r.v.size() == 2);
        abs_(t, TID, -1);
        syn(t, 400);
        check("up-na-ultima-posicao", r.v.size() == 3 && r.is(2, 0, kTouchUp, 65535, 32767) && t.active() == 0 && p.in_use() == 0);
        // o mesmo slot de novo
        abs_(t, TID, 8);
        abs_(t, MX, 0);
        abs_(t, MY, 0);
        syn(t, 500);
        check("slot-reusado", r.v.size() == 4 && r.is(3, 0, kTouchDown, 0, 0));
        t.cancel_all(600);
        check("cancel-all-avisa-e-solta", r.v.size() == 5 && r.is(4, 0, kTouchCancel, 0, 0) && t.active() == 0 && p.in_use() == 0);
        t.cancel_all(700);
        check("cancel-all-sem-dedo-nao-faz-nada", r.v.size() == 5);
    }
    {  // dois dedos, ordem por slot, ids separados
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, SLOT, 0); abs_(t, TID, 1); abs_(t, MX, 100); abs_(t, MY, 200);
        abs_(t, SLOT, 1); abs_(t, TID, 2); abs_(t, MX, 900); abs_(t, MY, 1800);
        syn(t, 1);
        check("dois-dedos-dois-down-ids-0-e-1", r.v.size() == 2 && r.is(0, 0, kTouchDown, 6553, 6553) && r.is(1, 1, kTouchDown, 58981, 58981) && t.active() == 2);
        abs_(t, SLOT, 1); abs_(t, TID, -1);
        abs_(t, SLOT, 0); abs_(t, TID, -1);
        syn(t, 2);
        check("dois-up-no-mesmo-quadro-na-ordem-dos-slots", r.v.size() == 4 && r.v[2].a == 0 && r.v[2].b == kTouchUp && r.v[3].a == 1 && r.v[3].b == kTouchUp);
    }
    {  // o toque so existe quando a posicao e conhecida
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, SLOT, 0); abs_(t, TID, 1); abs_(t, MX, 100);
        syn(t, 1);
        check("so-x-ainda-nao-ha-down", r.v.empty() && t.active() == 0);
        abs_(t, MY, 50);
        syn(t, 2);
        check("down-quando-o-y-chega", r.v.size() == 1 && r.is(0, 0, kTouchDown, 6553, 1638) && r.v[0].t == 2);
    }
    {  // acabou antes de saber onde: nunca existiu; toque de um quadro so: down e up juntos
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, SLOT, 0); abs_(t, TID, 1);
        abs_(t, TID, -1);
        syn(t, 1);
        check("fim-antes-da-posicao-nao-gera-nada", r.v.empty() && p.in_use() == 0);
        abs_(t, SLOT, 0); abs_(t, TID, 9); abs_(t, MX, 100); abs_(t, MY, 200);
        syn(t, 1);
        check("fim-esquecido-nao-vira-up-fantasma-no-toque-seguinte", r.v.size() == 1 && r.is(0, 0, kTouchDown, 6553, 6553) && t.active() == 1);
        abs_(t, TID, -1);
        syn(t, 1);
        r.v.clear();
        abs_(t, SLOT, 0); abs_(t, TID, 2); abs_(t, MX, 1000); abs_(t, MY, 2000);
        abs_(t, TID, -1);
        syn(t, 2);
        check("toque-de-um-quadro-so", r.v.size() == 2 && r.is(0, 0, kTouchDown, 65535, 65535) && r.is(1, 0, kTouchUp, 65535, 65535) && p.in_use() == 0);
    }
    {  // slot fora da faixa e ignorado; sem SLOT o slot e o 0
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, SLOT, 10); abs_(t, TID, 1); abs_(t, MX, 1); abs_(t, MY, 1);
        abs_(t, SLOT, -1); abs_(t, TID, 1); abs_(t, MX, 1); abs_(t, MY, 1);
        syn(t, 1);
        check("slot-fora-da-faixa-ignorado", r.v.empty() && t.active() == 0);
        abs_(t, TID, 3); abs_(t, MX, 5); abs_(t, MY, 5);  // o slot atual segue -1
        syn(t, 2);
        check("slot-negativo-ignora-tudo", r.v.empty());
        abs_(t, SLOT, 9); abs_(t, TID, 3); abs_(t, MX, 5); abs_(t, MY, 5);
        syn(t, 3);
        check("slot-9-vale", r.v.size() == 1 && r.v[0].a == 0);
    }
    {  // os dez dedos do DDS sao compartilhados entre dispositivos
        Rec r;
        IdPool p;
        Tracker a(mt_caps(), 0, &p, &r), b(mt_caps(), 1, &p, &r);
        for (int i = 0; i < 10; i++) { abs_(a, SLOT, i); abs_(a, TID, i + 1); abs_(a, MX, 10 * i); abs_(a, MY, 10 * i); }
        syn(a, 1);
        check("dez-dedos-no-primeiro", r.v.size() == 10 && p.in_use() == 10);
        abs_(b, SLOT, 0); abs_(b, TID, 1); abs_(b, MX, 1); abs_(b, MY, 1);
        syn(b, 2);
        check("onze-o-dedo-do-segundo-nao-conta", r.v.size() == 10 && b.active() == 0);
        abs_(b, MX, 2);
        syn(b, 3);
        check("e-nao-vira-move", r.v.size() == 10);
        abs_(a, SLOT, 3); abs_(a, TID, -1);
        syn(a, 4);
        abs_(b, SLOT, 0); abs_(b, TID, 2); abs_(b, MX, 7); abs_(b, MY, 7);
        syn(b, 5);
        check("quando-um-sai-o-seguinte-pega-o-id-livre", r.v.size() == 12 && r.v[11].b == kTouchDown && r.v[11].a == 3 && b.active() == 1);
        b.reset();
        check("reset-libera-os-ids-do-dispositivo", p.in_use() == 9 && b.active() == 0 && r.v.size() == 12);
    }
    {  // SYN_DROPPED: cancela e descarta o quadro seguinte
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, SLOT, 0); abs_(t, TID, 1); abs_(t, MX, 10); abs_(t, MY, 10);
        syn(t, 1);
        t.feed(EV_SYN, SYN_DROPPED, 0, 2);
        check("dropped-cancela-o-dedo", r.v.size() == 2 && r.is(1, 0, kTouchCancel, 655, 327) && p.in_use() == 0);
        abs_(t, SLOT, 0); abs_(t, TID, 2); abs_(t, MX, 500); abs_(t, MY, 500);
        syn(t, 3);
        check("dropped-descarta-ate-o-proximo-syn", r.v.size() == 2 && t.active() == 0);
        abs_(t, SLOT, 0); abs_(t, TID, 3); abs_(t, MX, 500); abs_(t, MY, 1000);
        syn(t, 4);
        check("depois-do-syn-tudo-volta-ao-normal", r.v.size() == 3 && r.is(2, 0, kTouchDown, 32767, 32767));
    }
    {  // um id novo sem up do anterior no mesmo slot nao duplica o down
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, SLOT, 0); abs_(t, TID, 1); abs_(t, MX, 10); abs_(t, MY, 10);
        syn(t, 1);
        abs_(t, TID, 2);
        syn(t, 2);
        check("tracking-id-novo-com-dedo-ativo-nao-duplica", r.v.size() == 1 && t.active() == 1);
    }

    // ---- ponteiro absoluto de um dedo (tablet) ----
    {
        Rec r;
        IdPool p;
        Tracker t(st_caps(), 0, &p, &r);
        abs_(t, ABS_X, 16000); abs_(t, ABS_Y, 8000);
        syn(t, 1);
        check("st-passar-o-ponteiro-sem-botao-nao-toca", r.v.empty());
        t.feed(EV_KEY, BTN_LEFT, 1, 0);
        syn(t, 2);
        check("st-botao-gera-down-na-posicao", r.v.size() == 1 && r.is(0, 0, kTouchDown, normalize_axis(16000, AbsRange{0, 32767}), normalize_axis(8000, AbsRange{0, 32767})));
        abs_(t, ABS_X, 32767);
        syn(t, 3);
        check("st-arrastar-e-move", r.v.size() == 2 && r.is(1, 0, kTouchMove, 65535, r.v[1].y));
        t.feed(EV_KEY, BTN_LEFT, 0, 0);
        syn(t, 4);
        check("st-soltar-e-up", r.v.size() == 3 && r.v[2].b == kTouchUp && r.v[2].x == 65535);
        t.feed(EV_KEY, BTN_TOUCH, 1, 0);
        syn(t, 5);
        check("st-tocar-de-novo-no-mesmo-ponto", r.v.size() == 4 && r.v[3].b == kTouchDown && r.v[3].x == 65535);
        t.feed(EV_KEY, BTN_TOUCH, 2, 0);
        syn(t, 6);
        check("st-botao-valor-2-e-ignorado", r.v.size() == 4);
        t.feed(EV_KEY, BTN_TOUCH, 0, 0);
        syn(t, 7);
        t.feed(EV_KEY, evc::KEY_A, 1, 0);
        check("st-sem-teclado-tecla-e-ignorada", r.v.size() == 5 && r.v[4].b == kTouchUp);
    }
    {  // st: o clique no primeiro quadro, antes de qualquer posicao, espera
        Rec r;
        IdPool p;
        Tracker t(st_caps(), 0, &p, &r);
        t.feed(EV_KEY, BTN_LEFT, 1, 0);
        syn(t, 1);
        check("st-clique-sem-posicao-espera", r.v.empty());
        abs_(t, ABS_X, 0); abs_(t, ABS_Y, 0);
        syn(t, 2);
        check("st-down-quando-a-posicao-chega", r.v.size() == 1 && r.is(0, 0, kTouchDown, 0, 0));
    }
    {  // mt ignora ABS_X/ABS_Y e BTN_TOUCH
        Rec r;
        IdPool p;
        Tracker t(mt_caps(), 0, &p, &r);
        abs_(t, ABS_X, 5); abs_(t, ABS_Y, 5);
        t.feed(EV_KEY, BTN_TOUCH, 1, 0);
        syn(t, 1);
        check("mt-ignora-os-eixos-e-o-botao-de-um-dedo", r.v.empty() && t.active() == 0);
    }

    // ---- teclado ----
    {
        Rec r;
        IdPool p;
        DevCaps c;
        c.keyboard = true;
        Tracker t(c, 0, &p, &r);
        t.feed(EV_KEY, 30, 1, 11);
        t.feed(EV_KEY, 30, 2, 12);
        t.feed(EV_KEY, 30, 0, 13);
        check("teclado-desce-repete-solta", r.v.size() == 3 && r.is_key(0, 30, kKeyDown) && r.is_key(1, 30, kKeyRepeat) && r.is_key(2, 30, kKeyUp) && r.v[0].t == 11 && r.v[2].t == 13);
        t.feed(EV_KEY, 30, 3, 0);
        t.feed(EV_KEY, 30, -1, 0);
        t.feed(EV_KEY, 0, 1, 0);
        t.feed(EV_KEY, 768, 1, 0);
        check("teclado-valor-e-codigo-invalidos-sao-ignorados", r.v.size() == 3);
        t.feed(EV_KEY, 767, 1, 0);
        t.feed(EV_KEY, 1, 1, 0);
        check("teclado-codigos-limite", r.v.size() == 5 && r.is_key(3, 767, kKeyDown) && r.is_key(4, 1, kKeyDown));
        t.feed(EV_KEY, BTN_LEFT, 1, 0);
        t.feed(EV_KEY, BTN_TOUCH, 1, 0);
        t.feed(EV_KEY, 0x100, 1, 0);
        t.feed(EV_KEY, 0x15f, 1, 0);
        check("teclado-nao-repassa-botoes", r.v.size() == 5);
        t.feed(EV_KEY, 0x160, 1, 0);  // BTN_DIGI e o que vem depois de BTN_GEAR_UP: 0x160 e KEY_OK
        check("teclado-repassa-o-que-vem-depois-dos-botoes", r.v.size() == 6 && r.is_key(5, 0x160, kKeyDown));
        t.feed(EV_ABS, ABS_X, 5, 0);
        t.feed(EV_SYN, SYN_REPORT, 0, 0);
        check("teclado-nao-liga-para-abs-e-syn", r.v.size() == 6);
    }
    {
        Rec r;
        IdPool p;
        Tracker t(DevCaps(), 0, &p, &r);
        t.feed(EV_KEY, 30, 1, 0);
        check("sem-a-capacidade-a-tecla-e-ignorada", r.v.empty());
    }
    {  // teclado e toque no mesmo dispositivo
        Rec r;
        IdPool p;
        DevCaps c = mt_caps();
        c.keyboard = true;
        Tracker t(c, 0, &p, &r);
        t.feed(EV_KEY, 30, 1, 0);
        abs_(t, SLOT, 0); abs_(t, TID, 1); abs_(t, MX, 0); abs_(t, MY, 0);
        syn(t, 1);
        check("teclado-e-toque-no-mesmo-dispositivo", r.v.size() == 2 && r.v[0].key && r.v[1].b == kTouchDown);
    }

    if (failures) { printf("%d teste(s) falharam\n", failures); return 1; }
    printf("todos os testes passaram\n");
    return 0;
}
