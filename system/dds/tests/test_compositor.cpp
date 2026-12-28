// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// compositor.h com o nucleo de verdade e memoria na pilha do processo (ASan pega leitura de buffer
// ja liberado). Os testes fazem o papel do Server: entregam cada acao do nucleo ao compositor.
#include "blend.h"
#include "compositor.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
static uint32_t mk(uint32_t b, uint32_t g, uint32_t r, uint32_t a) { return b | (g << 8) | (r << 16) | (a << 24); }
constexpr uint32_t kBlack = 0xFF000000u, kSentinel = 0xABABABABu;

// Memoria no heap: cada buffer e um new[] proprio, liberado de verdade em release().
class HeapMem : public MappedAllocator {
public:
    HeapMem() : next_(1), live_(0) { memset(p_, 0, sizeof p_); memset(n_, 0, sizeof n_); }
    ~HeapMem() { for (uint64_t i = 0; i < kMax; i++) delete[] p_[i]; }
    uint64_t alloc(uint64_t bytes) override {
        if (next_ >= kMax) return 0;
        const uint64_t h = next_++;
        p_[h] = new uint8_t[bytes];
        memset(p_[h], 0, bytes);
        n_[h] = bytes;
        live_++;
        return h;
    }
    void release(uint64_t h) override {
        if (h == 0 || h >= kMax || !p_[h]) return;
        delete[] p_[h];
        p_[h] = nullptr;
        n_[h] = 0;
        live_--;
    }
    uint8_t* ptr_of(uint64_t h) override { return h < kMax ? p_[h] : nullptr; }
    uint64_t size_of(uint64_t h) override { return h < kMax ? n_[h] : 0; }
    long live() const { return live_; }

private:
    static constexpr uint64_t kMax = 8192;
    uint64_t next_;
    long live_;
    uint8_t* p_[kMax];
    uint64_t n_[kMax];
};

static uint64_t g_now = 1000000000ull;
static uint64_t fake_clock() { return g_now; }

struct Rig {
    static constexpr uint32_t W = 32, H = 24;
    HeapMem mem;
    Core core;
    Scene scene;
    Compositor comp;
    uint32_t back[W * H];
    int cl;
    uint32_t win;
    uint64_t bufs[3];
    uint32_t created;
    Rig() : core(CoreConfig{W, H, 60000}, &mem), scene(W, H), comp(core, mem, scene, fake_clock), cl(-1), win(0), created(0) {
        for (auto& p : back) p = kSentinel;
        memset(bufs, 0, sizeof bufs);
    }
    // O Server: entrega as acoes ao compositor (ate esvaziar, como run_actions).
    void pump() {
        for (int round = 0; round < 16 && core.action_count(); round++) {
            std::vector<Action> v;
            for (size_t i = 0; i < core.action_count(); i++) v.push_back(core.action(i));
            core.clear_actions();
            for (const Action& a : v) {
                if (a.kind == ActionKind::WindowCreated) {
                    win = a.win;
                    created++;
                }
                if (a.kind == ActionKind::Send && a.msg.type == kMsgWindowBuffers && a.win == win)
                    for (int i = 0; i < 3; i++) bufs[i] = a.handles[i];
                comp.on_action(a);
            }
        }
    }
    int connect(uint32_t uid) {
        int c = -1;
        core.on_connect(uid, g_now, &c);
        Msg h;
        memset(&h, 0, sizeof h);
        h.type = kMsgHello;
        h.v[0] = kProtocolVersion;
        core.on_message(c, h, g_now);
        pump();
        return c;
    }
    uint32_t create(int c, uint32_t w, uint32_t h, uint32_t flags) {
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = kMsgCreateWindow;
        m.v[0] = w;
        m.v[1] = h;
        m.v[2] = flags;
        core.on_message(c, m, g_now);
        pump();
        return win;
    }
    void paint(int buf, uint32_t w, uint32_t h, uint32_t color) {
        uint32_t* p = reinterpret_cast<uint32_t*>(mem.ptr_of(bufs[buf]));
        uint32_t stride = 0, ww, hh;
        core.geometry_of(win, &ww, &hh, &stride);
        for (uint32_t y = 0; y < h; y++)
            for (uint32_t x = 0; x < w; x++) p[y * (stride / 4) + x] = color;
    }
    void commit(int c, uint32_t gen, int buf, int x, int y, int w, int h) {
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = kMsgCommit;
        m.v[kCommitWin] = win;
        m.v[kCommitGen] = gen;
        m.v[kCommitBuffer] = buf;
        m.v[kCommitX] = x;
        m.v[kCommitY] = y;
        m.v[kCommitW] = w;
        m.v[kCommitH] = h;
        core.on_message(c, m, g_now);
        pump();
    }
    void send(int c, uint32_t type, int64_t a = 0, int64_t b = 0, int64_t d = 0) {
        Msg m;
        memset(&m, 0, sizeof m);
        m.type = type;
        m.v[0] = a;
        m.v[1] = b;
        m.v[2] = d;
        core.on_message(c, m, g_now);
        pump();
    }
    uint32_t frame(Rect* out = nullptr) {
        Rect r[kDamageMax];
        g_now += 20000000ull;
        const uint32_t n = comp.frame(g_now, reinterpret_cast<uint8_t*>(back), W * 4, r);
        if (out) memcpy(out, r, sizeof r);
        pump();  // o nucleo gerou acoes (BUFFER_RELEASED, ...)
        return n;
    }
    uint32_t at(uint32_t x, uint32_t y) const { return back[y * W + x]; }
};

int main() {
    // um app, uma janela opaca de 8x6, o primeiro commit
    {
        Rig r;
        const int c = r.connect(10000);
        const uint32_t w = r.create(c, 8, 6, 1);
        check("janela-criada-vira-camada", w != 0 && r.scene.exists(w) && r.created == 1);
        r.frame();
        check("primeiro-quadro-pinta-tudo-de-preto", r.at(0, 0) == kBlack && r.at(31, 23) == kBlack);
        r.paint(0, 8, 6, mk(10, 20, 30, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        check("commit-so-marca-o-quadro", r.at(0, 0) == kBlack && r.comp.pending());
        check("commit-pede-quadro-ja", r.comp.wait_ms(g_now + 1000000000ull) == 0);
        const uint32_t n = r.frame();
        check("quadro-mostra-o-commit", n >= 1 && r.at(0, 0) == mk(10, 20, 30, 255) && r.at(7, 5) == mk(10, 20, 30, 255) && r.at(8, 0) == kBlack);
        check("sem-trabalho-nao-ha-o-que-esperar", !r.comp.pending() && r.comp.wait_ms(g_now) == -1);
        // so a area suja volta
        r.paint(1, 8, 6, mk(1, 2, 3, 255));
        r.commit(c, 0, 1, 2, 1, 3, 2);
        Rect out[kDamageMax];
        const uint32_t n2 = r.frame(out);
        check("so-a-area-suja-e-refeita", n2 == 1 && out[0].x0 == 2 && out[0].y0 == 1 && out[0].x1 == 5 && out[0].y1 == 3);
        check("pixel-da-area-suja-veio-do-novo-buffer", r.at(2, 1) == mk(1, 2, 3, 255) && r.at(4, 2) == mk(1, 2, 3, 255));
        check("fora-da-area-suja-ficou-o-antigo", r.at(0, 0) == mk(10, 20, 30, 255) && r.at(5, 1) == mk(10, 20, 30, 255));
        // ritmo: logo depois de um quadro espera o resto do periodo
        r.commit(c, 0, 2, 0, 0, 1, 1);
        const int wm = r.comp.wait_ms(g_now + 5000000ull);
        check("espera-o-resto-do-periodo-arredondado-para-cima", wm == 12 && r.comp.wait_ms(g_now + 17000000ull) == 0);
        check("due-respeita-o-ritmo", !r.comp.due(g_now + 5000000ull) && r.comp.due(g_now + 17000000ull));
    }
    // mailbox: dois commits no mesmo quadro, so o mais novo aparece
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        r.frame();
        r.paint(0, 8, 6, mk(100, 0, 0, 255));
        r.paint(1, 8, 6, mk(0, 100, 0, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.commit(c, 0, 1, 0, 0, 8, 6);
        r.frame();
        check("mailbox-o-mais-novo-vale", r.at(3, 3) == mk(0, 100, 0, 255));
    }
    // dois commits no mesmo quadro: o dano e a uniao (a tela ainda mostra o quadro de antes dos dois)
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        r.paint(0, 8, 6, mk(10, 10, 10, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.frame();
        r.paint(1, 8, 6, mk(10, 10, 10, 255));
        reinterpret_cast<uint32_t*>(r.mem.ptr_of(r.bufs[1]))[0] = mk(1, 1, 1, 255);  // mudou em (0,0)
        r.commit(c, 0, 1, 0, 0, 1, 1);
        r.paint(2, 8, 6, mk(10, 10, 10, 255));
        uint32_t stride = 0, w, h;
        r.core.geometry_of(r.win, &w, &h, &stride);
        reinterpret_cast<uint32_t*>(r.mem.ptr_of(r.bufs[2]))[0] = mk(1, 1, 1, 255);  // o app repete (0,0) no quadro seguinte
        reinterpret_cast<uint32_t*>(r.mem.ptr_of(r.bufs[2]))[5 * (stride / 4) + 7] = mk(2, 2, 2, 255);  // e muda (7,5)
        r.commit(c, 0, 2, 7, 5, 1, 1);
        Rect out[kDamageMax];
        r.frame(out);
        check("dano-de-dois-commits-e-a-uniao", r.at(0, 0) == mk(1, 1, 1, 255) && r.at(7, 5) == mk(2, 2, 2, 255));
    }
    // MOVE, SET_OPACITY e ANIMATE chegam a cena; transacao entra inteira no mesmo quadro
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 4, 4, 1);
        r.paint(0, 4, 4, mk(50, 50, 50, 255));
        r.commit(c, 0, 0, 0, 0, 4, 4);
        r.frame();
        r.send(c, kMsgMove, r.win, 10, 5);
        r.frame();
        check("move-chega", r.at(10, 5) == mk(50, 50, 50, 255) && r.at(0, 0) == kBlack);
        r.send(c, kMsgSetOpacity, r.win, 128);
        r.frame();
        check("opacidade-chega", r.at(10, 5) == px::over(px::scale(mk(50, 50, 50, 255), 128), kBlack));
        r.send(c, kMsgSetOpacity, r.win, 255);
        // transacao: move + commit no mesmo quadro
        r.paint(1, 4, 4, mk(200, 0, 0, 255));
        r.send(c, kMsgTxnBegin);
        r.send(c, kMsgMove, r.win, 20, 15);
        r.commit(c, 0, 1, 0, 0, 4, 4);
        int32_t px0 = 0, py0 = 0;
        r.scene.pos_of(r.win, &px0, &py0);
        check("transacao-aberta-nao-mexe-na-cena", px0 == 10 && py0 == 5);
        r.send(c, kMsgTxnEnd);
        r.frame();
        check("transacao-aparece-inteira-no-quadro", r.at(20, 15) == mk(200, 0, 0, 255) && r.at(10, 5) == kBlack);
        // animate: posicao 20,15 -> 4,2 em 100 ms
        Msg a;
        memset(&a, 0, sizeof a);
        a.type = kMsgAnimate;
        a.v[kAnimWin] = r.win;
        a.v[kAnimProp] = 1;
        a.v[kAnimX] = 4;
        a.v[kAnimY] = 2;
        a.v[kAnimMs] = 100;
        a.v[kAnimCurve] = 0;
        r.core.on_message(c, a, g_now);
        r.pump();
        check("animacao-pede-quadros", r.comp.pending());
        for (int i = 0; i < 6; i++) r.frame();
        check("animacao-anda-e-termina", !r.scene.animating() && r.at(4, 2) == mk(200, 0, 0, 255));
        check("animacao-no-fim-nada-a-fazer", !r.comp.pending());
        // a curva do ANIMATE chega: no quarto do tempo, ease anda bem menos que linear
        Msg e = a;
        e.v[kAnimX] = 20;
        e.v[kAnimY] = 15;
        e.v[kAnimCurve] = 1;
        r.core.on_message(c, e, g_now);
        r.pump();
        g_now += 25000000ull;
        Rect tmp[kDamageMax];
        r.comp.frame(g_now, reinterpret_cast<uint8_t*>(r.back), Rig::W * 4, tmp);
        int32_t ex = 0, ey = 0;
        r.scene.pos_of(r.win, &ex, &ey);
        check("curva-ease-chega-ao-cena", ex > 4 && ex < 4 + 16 / 4 - 1);
    }
    // fundo e volta: snapshot
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        r.paint(0, 8, 6, mk(10, 20, 30, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.frame();
        const long before = r.mem.live();
        check("vai-para-o-fundo", r.core.on_background(r.win));
        r.pump();
        r.frame();
        check("janela-no-fundo-segue-desenhada", r.at(0, 0) == mk(10, 20, 30, 255) && r.core.wstate_of(r.win) == kWinReclaimed);
        check("esperando-nao-ha-quadro", !r.comp.pending() && r.comp.wait_ms(g_now) > 0);
        g_now += Compositor::kLingerNs;
        check("prazo-vencido-pede-quadro", r.comp.pending());
        r.frame();
        check("janela-no-fundo-some-depois-do-prazo", r.at(0, 0) == kBlack);
        check("snapshot-ficou-so-ele-vivo", r.core.snapshot_handle(r.win) != 0 && r.mem.live() < before);
        const uint8_t* snap = r.mem.ptr_of(r.core.snapshot_handle(r.win));
        check("snapshot-tem-os-pixels", snap && reinterpret_cast<const uint32_t*>(snap)[0] == mk(10, 20, 30, 255));
        check("volta-ao-primeiro-plano", r.core.on_foreground(r.win, g_now));
        r.pump();
        r.frame();
        check("volta-mostrando-o-snapshot-sem-esperar-o-app", r.at(0, 0) == mk(10, 20, 30, 255) && r.at(7, 5) == mk(10, 20, 30, 255));
        // o app responde com buffers novos: o primeiro quadro troca tudo e solta o snapshot
        r.paint(0, 8, 6, mk(0, 0, 200, 255));
        r.commit(c, 1, 0, 0, 0, 1, 1);  // dano de 1 pixel, mas a troca e inteira (veio do snapshot)
        r.frame();
        check("primeiro-quadro-depois-do-snapshot-troca-tudo", r.at(0, 0) == mk(0, 0, 200, 255) && r.at(7, 5) == mk(0, 0, 200, 255));
        check("snapshot-liberado-no-primeiro-quadro", r.core.snapshot_handle(r.win) == 0);
        // quadro seguinte com dano pequeno volta a ser incremental
        r.paint(1, 8, 6, mk(9, 9, 9, 255));
        r.commit(c, 1, 1, 3, 3, 1, 1);
        Rect out[kDamageMax];
        const uint32_t n = r.frame(out);
        check("depois-volta-a-ser-incremental", n == 1 && out[0].x1 - out[0].x0 == 1);
    }
    // fundo antes de qualquer quadro: sem snapshot, nada a mostrar, e sem ponteiro pendurado
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        check("fundo-sem-quadro", r.core.on_background(r.win));
        r.pump();
        r.frame();
        check("recolhida-sem-snapshot-fica-sem-buffer", r.core.wstate_of(r.win) == kWinReclaimed && r.core.snapshot_handle(r.win) == 0);
        check("volta-sem-snapshot", r.core.on_foreground(r.win, g_now));
        r.pump();
        r.frame();
        check("viva-sem-quadro-nao-desenha", r.at(0, 0) == kBlack);
        r.paint(0, 8, 6, mk(7, 7, 7, 255));
        r.commit(c, 1, 0, 0, 0, 8, 6);
        r.frame();
        check("e-aparece-no-primeiro-commit", r.at(0, 0) == mk(7, 7, 7, 255));
    }
    // troca de app: a anterior fica ate a nova mostrar o primeiro quadro
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        const uint32_t old = r.win;
        r.paint(0, 8, 6, mk(10, 20, 30, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.frame();
        r.core.on_background(old);
        r.pump();
        r.frame();
        const int c2 = r.connect(10001);
        r.create(c2, 8, 6, 1);
        r.frame();
        check("nova-janela-criada", r.win != old);
        check("nova-sem-quadro-a-anterior-continua", r.at(0, 0) == mk(10, 20, 30, 255));
        r.paint(0, 8, 6, mk(0, 0, 200, 255));
        r.commit(c2, 0, 0, 0, 0, 8, 6);
        r.frame();
        check("nova-desenhou-e-a-anterior-saiu", r.at(0, 0) == mk(0, 0, 200, 255) && !r.scene.touchable(old));
    }
    // destruir e desconectar
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        r.paint(0, 8, 6, mk(10, 20, 30, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.frame();
        const uint32_t w = r.win;
        r.send(c, kMsgDestroyWindow, w);
        r.frame();
        check("destruir-tira-a-camada-e-limpa-a-tela", !r.scene.exists(w) && r.at(0, 0) == kBlack);
        const uint32_t w2 = r.create(c, 8, 6, 1);
        r.paint(0, 8, 6, mk(1, 1, 1, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.core.on_disconnect(c);
        r.pump();
        r.frame();
        check("desconectar-limpa-tudo", !r.scene.exists(w2) && r.at(0, 0) == kBlack && r.mem.live() == 0);
    }
    // commit seguido de destruir antes do quadro
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        r.paint(0, 8, 6, mk(10, 20, 30, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.send(c, kMsgDestroyWindow, r.win);
        check("commit-e-destroy-tiram-a-camada", !r.scene.exists(r.win));
        r.frame();
        check("e-nada-aparece", r.at(0, 0) == kBlack);
        check("sem-commit-esperando-depois", !r.comp.pending());
    }
    // resize
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        r.paint(0, 8, 6, mk(10, 20, 30, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.frame();
        r.send(c, kMsgResize, r.win, 16, 12);
        r.frame();
        check("redimensionar-mantem-o-quadro-velho-ate-o-novo", r.at(0, 0) == mk(10, 20, 30, 255) && r.at(10, 8) == kBlack);
        r.paint(0, 16, 12, mk(5, 6, 7, 255));
        r.commit(c, 1, 0, 0, 0, 16, 12);
        r.frame();
        check("novo-tamanho-aparece", r.at(15, 11) == mk(5, 6, 7, 255) && r.at(0, 0) == mk(5, 6, 7, 255));
    }
    // faixas: janela do sistema por cima da do app, mesmo tendo sido criada antes dela
    {
        Rig r;
        const int cs = r.connect(1001);
        r.create(cs, 8, 6, 0);
        const uint32_t ws = r.win;
        uint64_t bs[3];
        memcpy(bs, r.bufs, sizeof bs);
        r.paint(0, 4, 3, mk(128, 128, 128, 128));
        const int ca = r.connect(10000);
        r.create(ca, 8, 6, 1);
        const uint32_t wa = r.win;
        r.paint(0, 8, 6, mk(0, 0, 255, 255));
        r.commit(ca, 0, 0, 0, 0, 8, 6);
        r.win = ws;
        memcpy(r.bufs, bs, sizeof bs);
        r.commit(cs, 0, 0, 0, 0, 4, 3);
        r.frame();
        check("sistema-fica-por-cima-do-app", ws != wa && r.at(0, 0) == px::over(mk(128, 128, 128, 128), mk(0, 0, 255, 255)) && r.at(6, 5) == mk(0, 0, 255, 255));
    }
    // acao de snapshot de uma janela que ja morreu / de handles que nao sao dela: nao copia nada
    {
        Rig r;
        const int c = r.connect(10000);
        r.create(c, 8, 6, 1);
        r.paint(0, 8, 6, mk(10, 20, 30, 255));
        r.commit(c, 0, 0, 0, 0, 8, 6);
        r.frame();
        Action a;
        memset(&a, 0, sizeof a);
        a.kind = ActionKind::SnapshotCopy;
        a.win = r.win;
        a.handles[0] = r.bufs[1];
        a.handles[1] = r.bufs[2];
        const long live = r.mem.live();
        r.comp.on_action(a);  // a janela esta viva (nao Reclaiming): ignora
        check("snapshot-de-janela-que-nao-esta-recolhendo-e-ignorado", r.core.wstate_of(r.win) == kWinLive && r.mem.live() == live);
        a.win = 9999;
        r.comp.on_action(a);
        check("snapshot-de-janela-que-nao-existe-e-ignorado", true);
    }
    // sequencia aleatoria: sob ASan, ler buffer liberado derruba o teste
    {
        bool survived = true;
        for (int round = 0; round < 30; round++) {
            srand(round + 1);
            Rig r;
            int cl[3] = {-1, -1, -1};
            uint32_t wins[3] = {0, 0, 0};
            uint64_t bh[3][3];
            uint32_t gen[3] = {0, 0, 0};
            memset(bh, 0, sizeof bh);
            for (int step = 0; step < 200; step++) {
                const int k = rand() % 3;
                const int op = rand() % 9;
                if (cl[k] < 0) {
                    cl[k] = r.connect(10000 + k);
                    wins[k] = r.create(cl[k], 8, 6, rand() % 2);
                    memcpy(bh[k], r.bufs, sizeof bh[k]);
                    gen[k] = 0;
                    continue;
                }
                r.win = wins[k];
                memcpy(r.bufs, bh[k], sizeof r.bufs);
                switch (op) {
                case 0:
                case 1: {
                    const int b = rand() % 3;
                    if (r.mem.ptr_of(r.bufs[b])) r.paint(b, 4, 3, mk(rand() % 255, rand() % 255, 0, 255));
                    r.commit(cl[k], gen[k], b, 0, 0, 4, 3);
                    break;
                }
                case 2: r.core.on_background(wins[k]); r.pump(); break;
                case 3: r.core.on_foreground(wins[k], g_now); r.pump(); memcpy(bh[k], r.bufs, sizeof bh[k]); break;
                case 4: r.send(cl[k], kMsgMove, wins[k], rand() % 30 - 5, rand() % 20 - 5); break;
                case 5: r.send(cl[k], kMsgSetOpacity, wins[k], rand() % 256); break;
                case 6: r.send(cl[k], kMsgResize, wins[k], 4 + rand() % 12, 3 + rand() % 10); memcpy(bh[k], r.bufs, sizeof bh[k]); gen[k]++; break;
                case 7:
                    r.core.on_disconnect(cl[k]);
                    r.pump();
                    cl[k] = -1;
                    break;
                case 8: r.frame(); break;
                }
                if (rand() % 3 == 0) r.frame();
            }
            r.frame();
        }
        check("sequencia-aleatoria-nao-le-memoria-liberada", survived);
    }
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
