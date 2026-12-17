// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "../rfb.h"

#include <stdio.h>
#include <string.h>

#include <string>
#include <vector>

static int g_fail = 0, g_total = 0;
static void check(const char* name, bool ok) {
    g_total++;
    if (!ok) {
        printf("FALHOU %s\n", name);
        g_fail++;
    }
}

typedef std::string S;
static S u8(unsigned v) { return S(1, char(v)); }
static S u16(unsigned v) { return u8(v >> 8) + u8(v & 255); }
static S u32(uint32_t v) { return u16(v >> 16) + u16(v & 0xffff); }
static S pf() {  // formato de pixel qualquer do servidor (o cliente impoe o seu)
    return u8(32) + u8(24) + u8(0) + u8(1) + u16(255) + u16(255) + u16(255) + u8(16) + u8(8) + u8(0) + S(3, '\0');
}
static S server_init(unsigned w, unsigned h, const S& name = "qemu") { return u16(w) + u16(h) + pf() + u32(uint32_t(name.size())) + name; }
static S raw_rect(unsigned x, unsigned y, unsigned w, unsigned h, uint8_t fill) {
    return u16(x) + u16(y) + u16(w) + u16(h) + u32(0) + S(size_t(w) * h * 4, char(fill));
}
static S update(const std::vector<S>& rects) { return u8(0) + u8(0) + u16(unsigned(rects.size())) + [&] { S s; for (auto& r : rects) s += r; return s; }(); }

static bool feed(rfb::Client& c, const S& s) { return c.feed(reinterpret_cast<const uint8_t*>(s.data()), s.size()); }
static bool feed_bytewise(rfb::Client& c, const S& s) {
    for (char ch : s)
        if (!c.feed(reinterpret_cast<const uint8_t*>(&ch), 1)) return false;
    return true;
}

static S full_open(rfb::Client& c, unsigned w, unsigned h) {
    S out;
    feed(c, "RFB 003.008\n");
    out += c.take_out();
    feed(c, u8(1) + u8(1));
    out += c.take_out();
    feed(c, u32(0));
    out += c.take_out();
    feed(c, server_init(w, h));
    out += c.take_out();
    return out;
}

int main() {
    {  // 3.8 completo, bytes exatos
        rfb::Client c;
        feed(c, "RFB 003.008\n");
        check("versao-38-responde", c.take_out() == "RFB 003.008\n");
        feed(c, u8(2) + u8(2) + u8(1));
        check("escolhe-sem-senha", c.take_out() == u8(1) && c.state() == rfb::State::SecResult);
        feed(c, u32(0));
        check("clientinit-compartilhado", c.take_out() == u8(1) && c.state() == rfb::State::ServerInit);
        feed(c, server_init(64, 32, "tela"));
        const S out = c.take_out();
        S want = u8(0) + u8(0) + u16(0) + u8(32) + u8(24) + u8(0) + u8(1) + u16(255) + u16(255) + u16(255) + u8(16) + u8(8) + u8(0) + S(3, '\0');
        want += u8(2) + u8(0) + u16(2) + u32(0) + u32(uint32_t(-223));
        want += u8(3) + u8(0) + u16(0) + u16(0) + u16(64) + u16(32);
        check("serverinit-manda-formato-encodings-e-pedido", c.running() && out == want);
        check("tamanho-e-nome", c.width() == 64 && c.height() == 32 && c.stride() == 256 && c.name() == "tela");
        bool rs = false;
        auto d = c.take_damage(&rs);
        check("primeiro-dano-e-a-tela-toda", rs && d.size() == 1 && d[0].w == 64 && d[0].h == 32);
    }
    {  // 3.7: sem resultado de seguranca
        rfb::Client c;
        feed(c, "RFB 003.007\n");
        check("versao-37-responde", c.take_out() == "RFB 003.007\n");
        feed(c, u8(1) + u8(1));
        check("37-vai-direto-ao-clientinit", c.take_out() == u8(1) + u8(1) && c.state() == rfb::State::ServerInit);
    }
    {  // versao maior que 3.8 responde 3.8
        rfb::Client c;
        feed(c, "RFB 003.889\n");
        check("versao-maior-responde-38", c.take_out() == "RFB 003.008\n");
    }
    {
        const char* bad[] = {"RFB 003.003\n", "RFB 003.006\n", "RFB 004.000\n", "HTTP/1.1 200", "RFB 003.00x\n", "RFB 003.008X"};
        for (const char* b : bad) {
            rfb::Client c;
            check(b, !feed(c, b) && c.state() == rfb::State::Failed && c.error());
        }
    }
    {
        rfb::Client c;
        feed(c, "RFB 003.008\n");
        c.take_out();
        check("so-senha-vnc-recusa", !feed(c, u8(1) + u8(2)));
        rfb::Client d;
        feed(d, "RFB 003.008\n");
        check("zero-tipos-recusa", !feed(d, u8(0) + u32(3) + "no!"));
        rfb::Client e;
        feed(e, "RFB 003.008\n");
        feed(e, u8(1) + u8(1));
        check("seguranca-falhou-recusa", !feed(e, u32(1)));
        check("erro-e-pegajoso", !feed(e, "x") && e.state() == rfb::State::Failed);
        e.take_out();  // o que ja estava na fila antes do erro
        check("sem-saida-depois-do-erro", (e.key(65, true), e.pointer(0, 0, 0), e.take_out().empty()));
    }
    {  // tamanhos ruins no ServerInit
        const unsigned dims[][2] = {{0, 10}, {10, 0}, {8193, 10}, {8192, 8192}};
        for (auto& d : dims) {
            rfb::Client c;
            feed(c, "RFB 003.008\n");
            feed(c, u8(1) + u8(1));
            feed(c, u32(0));
            check("tamanho-ruim", !feed(c, server_init(d[0], d[1])));
        }
        rfb::Client c;
        feed(c, "RFB 003.008\n");
        feed(c, u8(1) + u8(1));
        feed(c, u32(0));
        check("nome-comprido-recusa", !feed(c, u16(10) + u16(10) + pf() + u32(100000)));
    }
    {  // mesmo resultado em pedacos de 1 byte
        rfb::Client a, b;
        S stream = "RFB 003.008\n";
        feed(a, "RFB 003.008\n");
        feed(b, "RFB 003.008\n");
        a.take_out();
        b.take_out();
        S rest = u8(1) + u8(1) + u32(0) + server_init(20, 10, "n") + update({raw_rect(2, 3, 4, 2, 0xAB), raw_rect(0, 0, 1, 1, 0x11)}) + u8(2);
        check("inteiro-ok", feed(a, rest));
        check("byte-a-byte-ok", feed_bytewise(b, rest));
        check("mesmos-pixels", a.running() && b.running() && !memcmp(a.pixels(), b.pixels(), 20 * 10 * 4));
        check("mesma-saida", a.take_out() == b.take_out());
    }
    {  // Raw: cola no lugar certo e acumula dano
        rfb::Client c;
        full_open(c, 16, 8);
        bool rs;
        c.take_damage(&rs);
        check("raw-ok", feed(c, update({raw_rect(3, 2, 4, 3, 0x7f), raw_rect(0, 7, 16, 1, 0x22)})));
        bool ok = true;
        for (unsigned y = 0; y < 8; y++)
            for (unsigned x = 0; x < 16; x++) {
                const uint8_t* px = c.pixels() + y * c.stride() + x * 4;
                uint8_t want = 0;
                if (x >= 3 && x < 7 && y >= 2 && y < 5) want = 0x7f;
                if (y == 7) want = 0x22;
                ok = ok && px[0] == want && px[3] == want;
            }
        check("raw-pixels-no-lugar", ok);
        auto d = c.take_damage(&rs);
        check("dano-dos-dois-retangulos", !rs && d.size() == 2 && d[0].x == 3 && d[0].y == 2 && d[0].w == 4 && d[0].h == 3 && d[1].y == 7 && d[1].w == 16);
        check("dano-some-depois-de-pegar", c.take_damage(&rs).empty());
    }
    {  // so atualizacao inteira conta
        rfb::Client c;
        full_open(c, 16, 8);
        check("sem-atualizacao-no-inicio", c.take_updates() == 0);
        const S u1 = update({raw_rect(0, 0, 2, 2, 1), raw_rect(4, 4, 2, 2, 2)});
        feed(c, u1.substr(0, u1.size() - 5));
        check("atualizacao-partida-nao-conta", c.take_updates() == 0);
        feed(c, u1.substr(u1.size() - 5));
        check("atualizacao-inteira-conta-1", c.take_updates() == 1 && c.take_updates() == 0);
        feed(c, update({}) + update({raw_rect(0, 0, 1, 1, 5)}) + u8(2));
        check("vazia-e-outra-contam-2", c.take_updates() == 2);
    }
    {  // retangulos ruins
        struct { const char* n; S r; } bad[] = {
            {"raw-fora-x", raw_rect(14, 0, 4, 1, 1)},
            {"raw-fora-y", raw_rect(0, 7, 1, 2, 1)},
            {"raw-largura-zero", u16(0) + u16(0) + u16(0) + u16(1) + u32(0)},
            {"raw-altura-zero", u16(0) + u16(0) + u16(1) + u16(0) + u32(0)},
            {"enc-hextile", u16(0) + u16(0) + u16(1) + u16(1) + u32(5)},
            {"enc-copyrect", u16(0) + u16(0) + u16(1) + u16(1) + u32(1)},
            {"enc-cursor", u16(0) + u16(0) + u16(1) + u16(1) + u32(uint32_t(-239))},
            {"raw-x-enorme", u16(65535) + u16(0) + u16(65535) + u16(1) + u32(0)},
        };
        for (auto& b : bad) {
            rfb::Client c;
            full_open(c, 16, 8);
            check(b.n, !feed(c, u8(0) + u8(0) + u16(1) + b.r));
        }
    }
    {  // DesktopSize
        rfb::Client c;
        full_open(c, 16, 8);
        bool rs;
        c.take_damage(&rs);
        feed(c, update({u16(0) + u16(0) + u16(32) + u16(24) + u32(uint32_t(-223)), raw_rect(30, 22, 2, 2, 9)}));
        check("desktopsize-muda-tamanho", c.running() && c.width() == 32 && c.height() == 24);
        auto d = c.take_damage(&rs);
        check("desktopsize-dano-e-tela-toda", rs && d.size() == 1 && d[0].w == 32 && d[0].h == 24);
        check("depois-do-novo-tamanho-aceita-raw", c.pixels()[22 * 32 * 4 + 30 * 4] == 9);
        rfb::Client e;
        full_open(e, 16, 8);
        check("desktopsize-ruim-recusa", !feed(e, update({u16(0) + u16(0) + u16(0) + u16(5) + u32(uint32_t(-223))})));
    }
    {  // tela cheia de 1280x800 (4 MB) em varios pedacos
        rfb::Client c;
        full_open(c, 1280, 800);
        const S u = update({raw_rect(0, 0, 1280, 800, 0x5a)});
        bool ok = true;
        for (size_t i = 0; i < u.size() && ok; i += 65536) ok = c.feed(reinterpret_cast<const uint8_t*>(u.data()) + i, std::min<size_t>(65536, u.size() - i));
        check("tela-cheia-em-pedacos", ok && c.pixels()[1280 * 800 * 4 - 1] == 0x5a && c.pixels()[0] == 0x5a);
        check("tela-cheia-de-uma-vez", [&] { rfb::Client d; full_open(d, 1280, 800); return feed(d, u) && d.pixels()[4] == 0x5a; }());
    }
    {  // Bell, mapa de cores, texto: pulados, inclusive em pedacos
        rfb::Client c;
        full_open(c, 16, 8);
        S s = u8(2) + u8(1) + u8(0) + u16(0) + u16(3) + S(18, 'x') + u8(3) + S(3, '\0') + u32(5) + "hello" + update({raw_rect(0, 0, 1, 1, 3)});
        check("pula-bell-mapa-texto", feed_bytewise(c, s) && c.pixels()[0] == 3);
        rfb::Client d;
        full_open(d, 16, 8);
        check("texto-grande-recusa", !feed(d, u8(3) + S(3, '\0') + u32(5u << 20)));
        rfb::Client e;
        full_open(e, 16, 8);
        S t = u8(3) + S(3, '\0') + u32(100000) + S(100000, 'z') + update({raw_rect(0, 0, 1, 1, 4)});
        bool ok = true;
        for (size_t i = 0; i < t.size() && ok; i += 7777) ok = e.feed(reinterpret_cast<const uint8_t*>(t.data()) + i, std::min<size_t>(7777, t.size() - i));
        check("texto-de-100k-pulado-em-pedacos", ok && e.pixels()[0] == 4);
    }
    {
        rfb::Client c;
        full_open(c, 16, 8);
        check("mensagem-desconhecida-recusa", !feed(c, u8(7)));
        rfb::Client d;
        full_open(d, 16, 8);
        check("mensagem-do-cliente-no-fio-recusa", !feed(d, u8(4)));
    }
    {  // eventos que o cliente manda
        rfb::Client c;
        full_open(c, 100, 50);
        c.key(0xff1b, true);
        c.key(0x61, false);
        c.pointer(1, 10, 20);
        c.pointer(0xff, 5, 5);
        c.pointer(0, -5, 999);
        c.pointer(2, 100, 50);
        c.request_update(true);
        const S o = c.take_out();
        S want = u8(4) + u8(1) + u16(0) + u32(0xff1b) + u8(4) + u8(0) + u16(0) + u32(0x61) + u8(5) + u8(1) + u16(10) + u16(20) +
                 u8(5) + u8(0x1f) + u16(5) + u16(5) + u8(5) + u8(0) + u16(0) + u16(49) + u8(5) + u8(2) + u16(99) + u16(49) +
                 u8(3) + u8(1) + u16(0) + u16(0) + u16(100) + u16(50);
        check("key-pointer-e-pedido-exatos", o == want);
        rfb::Client e;
        e.key(1, true);
        e.pointer(1, 1, 1);
        e.request_update(false);
        check("nada-sai-antes-de-rodar", e.take_out().empty());
    }
    {  // lixo nunca derruba o programa (rodar com ASan)
        uint32_t seed = 12345;
        auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
        for (int round = 0; round < 300; round++) {
            rfb::Client c;
            full_open(c, 40, 30);
            S junk;
            const int n = int(rnd() % 400);
            for (int i = 0; i < n; i++) junk += char(rnd());
            // metade das vezes comeca como uma atualizacao de verdade
            if (round & 1) junk = u8(0) + u8(0) + u16(1 + rnd() % 3) + junk;
            size_t i = 0;
            bool alive = true;
            while (i < junk.size() && alive) {
                const size_t k = 1 + rnd() % 50;
                alive = c.feed(reinterpret_cast<const uint8_t*>(junk.data()) + i, std::min(k, junk.size() - i));
                i += k;
            }
            bool rs;
            c.take_damage(&rs);
            c.take_out();
        }
        check("lixo-aleatorio-sobrevive", true);
        for (int round = 0; round < 200; round++) {
            rfb::Client c;
            S j;
            const int n = int(rnd() % 120);
            for (int i = 0; i < n; i++) j += char(rnd());
            if (round & 1) j = "RFB 003.008\n" + j;
            feed(c, j);
            c.take_out();
        }
        check("lixo-no-inicio-sobrevive", true);
    }
    if (g_fail) {
        printf("%d FALHOU de %d\n", g_fail, g_total);
        return 1;
    }
    printf("todos os testes passaram (%d)\n", g_total);
    return 0;
}
