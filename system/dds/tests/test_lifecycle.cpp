// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ciclo de memoria (fundo/frente/snapshot), cotas em bytes e prazo de resposta.
#include "core.h"
#include "testalloc.h"

#include <initializer_list>
#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const CoreConfig CFG = {1080, 2400, 60000};
static TestAlloc AL;
static Core C(CFG, &AL);
static uint64_t T = 0;
static const uint64_t SEC = 1000000000ULL;
static Action A[kMaxActions];
static size_t NA = 0;
static uint64_t H[3];
static const uint64_t B = 89600;  // 100x200: stride 448 * 200

static void drain() {
    NA = C.action_count();
    for (size_t i = 0; i < NA; i++) A[i] = C.action(i);
    C.clear_actions();
}
static void reset_with(const CoreConfig& cfg) { AL.reset(); C = Core(cfg, &AL); T = 0; NA = 0; }
static void reset() { reset_with(CFG); }

static Msg mk(uint32_t t, std::initializer_list<int64_t> v) {
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = t;
    size_t i = 0;
    for (int64_t x : v) m.v[i++] = x;
    return m;
}
static void snd(int c, const Msg& m) { C.on_message(c, m, T); drain(); }
static int active(uint32_t uid) {
    int c = -1;
    C.on_connect(uid, T, &c);
    snd(c, mk(kMsgHello, {2, 0}));
    return c;
}
static void bye(int c) { C.on_disconnect(c); drain(); }
static size_t nk(ActionKind k) {
    size_t n = 0;
    for (size_t i = 0; i < NA; i++) n += A[i].kind == k;
    return n;
}
static size_t cnt_send(uint32_t type) {
    size_t n = 0;
    for (size_t i = 0; i < NA; i++) n += A[i].kind == ActionKind::Send && A[i].msg.type == type;
    return n;
}
static const Action* sendof(uint32_t type) {
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == ActionKind::Send && A[i].msg.type == type) return &A[i];
    return nullptr;
}
static const Action* findk(ActionKind k) {
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == k) return &A[i];
    return nullptr;
}
static uint32_t errc() {
    const Action* e = sendof(kMsgError);
    return e ? uint32_t(e->msg.v[0]) : 0;
}
static bool closing(int c) { return C.state(c) == CState::Closing; }
static bool sends_valid() {
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == ActionKind::Send && !msg_check(A[i].msg, Dir::ToClient)) return false;
    return true;
}
static uint32_t mkwin(int c, int64_t w = 100, int64_t h = 200) {
    snd(c, mk(kMsgCreateWindow, {w, h, 0}));
    uint32_t id = 0;
    for (size_t i = 0; i < NA; i++) {
        if (A[i].kind == ActionKind::WindowCreated) id = A[i].win;
        if (A[i].kind == ActionKind::Send && A[i].msg.type == kMsgWindowBuffers)
            for (int k = 0; k < 3; k++) H[k] = A[i].handles[k];
    }
    return id;
}
static Msg cm(int64_t w, int64_t g, int64_t b) { return mk(kMsgCommit, {w, g, b, 0, 0, 10, 10, 0}); }
static bool present(uint32_t w) { const bool r = C.on_present(w); drain(); return r; }
static bool bg(uint32_t w) { const bool r = C.on_background(w); drain(); return r; }
static bool fg(uint32_t w) { const bool r = C.on_foreground(w, T); drain(); return r; }
static bool done(uint32_t w) { const bool r = C.on_snapshot_done(w, T); drain(); return r; }
static bool frame(uint32_t w, uint32_t seq, uint64_t target, uint64_t now) {
    const bool r = C.on_frame(w, seq, target, now);
    drain();
    return r;
}
static void tick(uint64_t now) { C.on_tick(now); drain(); }
static bool good() { return C.check_invariants() && AL.live() == long(C.live_handles()) && AL.doubles() == 0; }

// janela com um quadro exibido (buffer 0)
static uint32_t shown_win(int a) {
    const uint32_t w = mkwin(a);
    snd(a, cm(w, 0, 0));
    present(w);
    return w;
}

static uint64_t rs = 0xA24BAED4963EE407ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }
static uint32_t ids[128];
static int cls[128];
static size_t nid = 0;
static size_t c_snap = 0, c_warn = 0, c_recl = 0, c_fgs = 0, c_closes = 0;

static void track() {
    for (size_t i = 0; i < NA; i++) {
        if (A[i].kind == ActionKind::WindowCreated && nid < 128) {
            ids[nid] = A[i].win;
            cls[nid] = A[i].client;
            nid++;
        } else if (A[i].kind == ActionKind::WindowDestroyed) {
            for (size_t j = 0; j < nid; j++)
                if (ids[j] == A[i].win) { ids[j] = ids[nid - 1]; cls[j] = cls[nid - 1]; nid--; break; }
        } else if (A[i].kind == ActionKind::SnapshotCopy) {
            c_snap++;
        } else if (A[i].kind == ActionKind::Unresponsive) {
            c_warn++;
        } else if (A[i].kind == ActionKind::Send && A[i].msg.type == kMsgBuffersReclaimed) {
            c_recl++;
        } else if (A[i].kind == ActionKind::Send && A[i].msg.type == kMsgWindowBuffers && A[i].msg.v[1] > 0) {
            c_fgs++;
        }
    }
}

int main() {
    // ---- fundo sem quadro: recolhe na hora ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        check("bg-sem-quadro", bg(w) && cnt_send(kMsgBuffersReclaimed) == 1 && sends_valid() &&
                                   sendof(kMsgBuffersReclaimed)->msg.v[0] == w && nk(ActionKind::SnapshotCopy) == 0);
        check("bg-sem-quadro-libera-tudo", AL.live() == 0 && C.wstate_of(w) == kWinReclaimed &&
                                               C.total_windows() == 1 && C.uid_mem(10000) == 0 && good());
    }

    // ---- fundo com quadro: copia, depois libera ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = shown_win(a);
        check("bg-com-quadro", bg(w) && NA == 1 && nk(ActionKind::SnapshotCopy) == 1);
        const Action* sc = findk(ActionKind::SnapshotCopy);
        check("copia-origem-e-destino", sc && sc->win == w && sc->handles[0] == H[0] && sc->handles[1] != 0 &&
                                            sc->handles[1] != H[0] && sc->handles[1] != H[1] && sc->handles[1] != H[2]);
        check("durante-a-copia", AL.live() == 4 && C.wstate_of(w) == kWinReclaiming && C.uid_mem(10000) == 4 * B && good());
        snd(a, cm(w, 0, 1));
        check("commit-ignorado-na-copia", NA == 0 && C.state(a) == CState::Active);
        check("present-ignorado-na-copia", !present(w));
        check("bg-duas-vezes", !bg(w));
        check("copia-termina", done(w) && cnt_send(kMsgBuffersReclaimed) == 1 &&
                                   nk(ActionKind::SnapshotReady) == 1 && findk(ActionKind::SnapshotReady)->win == w &&
                                   NA == 2);
        check("so-o-snapshot-fica", AL.live() == 1 && C.wstate_of(w) == kWinReclaimed && C.uid_mem(10000) == B && good());
        check("done-de-novo", !done(w));
        // volta ao primeiro plano
        uint64_t old[3] = {H[0], H[1], H[2]};
        check("fg", fg(w) && NA == 1 && sends_valid());
        const Action* wb = sendof(kMsgWindowBuffers);
        check("fg-buffers-novos", wb && wb->msg.v[0] == w && wb->msg.v[1] == 1 && wb->msg.v[2] == 100 &&
                                      wb->msg.v[3] == 200 && wb->handles[0] != 0 && wb->handles[0] != old[0] &&
                                      wb->handles[1] != old[1] && wb->handles[2] != old[2]);
        check("fg-com-snapshot", AL.live() == 4 && C.wstate_of(w) == kWinLive && C.uid_mem(10000) == 4 * B && good());
        snd(a, cm(w, 1, 0));
        check("commit-da-geracao-nova", nk(ActionKind::Apply) == 1);
        check("primeiro-quadro-libera-snapshot", present(w) && AL.live() == 3 && C.uid_mem(10000) == 3 * B && good());
        check("fg-em-janela-viva", !fg(w));
    }

    // ---- frente durante a copia: adia ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = shown_win(a);
        bg(w);
        check("fg-durante-copia", fg(w) && NA == 0 && C.wstate_of(w) == kWinReclaiming);
        check("copia-termina-e-restaura", done(w) && NA == 3 && A[0].msg.type == kMsgBuffersReclaimed &&
                                              A[1].kind == ActionKind::SnapshotReady &&
                                              A[2].msg.type == kMsgWindowBuffers && A[2].msg.v[1] == 1 &&
                                              sends_valid() && C.wstate_of(w) == kWinLive && AL.live() == 4 && good());
    }

    // ---- retornos de janelas inexistentes ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        check("inexistentes", !bg(999) && !fg(999) && !done(999) && !present(999) && !frame(999, 0, 0, 0));
        check("done-sem-copia", !done(w));
    }

    // ---- sem memoria para o snapshot: recolhe sem snapshot ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = shown_win(a);
        AL.fail_after(0);
        check("snapshot-sem-memoria", bg(w) && nk(ActionKind::SnapshotCopy) == 0 && cnt_send(kMsgBuffersReclaimed) == 1 &&
                                          AL.live() == 0 && C.wstate_of(w) == kWinReclaimed && good());
    }

    // ---- resize e commit em janela recolhida ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        bg(w);
        snd(a, mk(kMsgResize, {w, 50, 60}));
        check("resize-ignorado", NA == 0 && C.state(a) == CState::Active);
        snd(a, cm(w, 0, 0));
        check("commit-ignorado-recolhida", NA == 0 && C.state(a) == CState::Active);
        snd(a, mk(kMsgMove, {w, 5, 5}));
        check("move-continua-valendo", nk(ActionKind::Apply) == 1);
        fg(w);
        const Action* wb = sendof(kMsgWindowBuffers);
        check("volta-no-tamanho-antigo", wb && wb->msg.v[2] == 100 && wb->msg.v[3] == 200 && wb->msg.v[1] == 1);
    }

    // ---- destruir e desconectar durante a copia ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = shown_win(a);
        bg(w);
        snd(a, mk(kMsgDestroyWindow, {w}));
        check("destroy-na-copia", nk(ActionKind::WindowDestroyed) == 1 && AL.live() == 0 && !done(w) && good());
        reset();
        const int b = active(10000);
        const uint32_t w2 = shown_win(b);
        bg(w2);
        bye(b);
        check("disconnect-na-copia", AL.live() == 0 && AL.doubles() == 0 && C.total_windows() == 0);
        reset();
        const int c = active(10000);
        const uint32_t w3 = shown_win(c);
        bg(w3);
        done(w3);
        bye(c);
        check("disconnect-recolhida", AL.live() == 0 && AL.doubles() == 0);
    }

    // ---- cotas em bytes ----
    reset();
    {
        const int a = active(10000);
        bool ok = true;
        for (int i = 0; i < 4; i++) ok = ok && mkwin(a, 1000, 1000) != 0;
        check("4-janelas-1000x1000", ok && C.uid_mem(10000) == 48384000ull);
        snd(a, mk(kMsgCreateWindow, {1000, 1000, 0}));
        check("quinta-estoura-48mb", errc() == kErrQuota && closing(a));
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a, 1080, 2400);
        check("tela-cheia-cabe", w != 0 && C.uid_mem(10000) == 31334400ull);
        snd(a, cm(w, 0, 0));
        present(w);
        snd(a, mk(kMsgResize, {w, 1080, 2400}));
        check("resize-tela-cheia-cabe", C.state(a) == CState::Active && C.uid_mem(10000) == 41779200ull &&
                                            C.retired_count() == 1 && good());
    }
    // cota padrao calculada da tela: 4 telas + 10%, piso de 48 MB
    check("cota-1080x2400-fica-no-piso", core_default_uid_quota(1080, 2400) == (48ull << 20));
    check("cota-tela-minuscula-no-piso", core_default_uid_quota(100, 100) == (48ull << 20));
    check("cota-1440x3200", core_default_uid_quota(1440, 3200) == 81100800ull);
    check("cota-nao-estoura-com-tela-absurda",
          core_default_uid_quota(0xFFFFFFFFu, 0xFFFFFFFFu) == 4724464025ull && core_default_uid_quota(0, 0) == (48ull << 20));
    {
        const CoreConfig big = {1440, 3200, 60000};
        reset_with(big);
        const int a = active(10000);
        const uint32_t w = mkwin(a, 1440, 3200);  // 55,3 MB: nao cabia nos 48 MB fixos
        check("tela-cheia-1440x3200-cabe", w != 0 && C.uid_mem(10000) == 55296000ull);
        snd(a, mk(kMsgCreateWindow, {1440, 3200, 0}));
        check("segunda-tela-cheia-1440x3200-estoura", errc() == kErrQuota && closing(a));
    }
    {  // sem teto global por padrao: 9 apps com janela cheia (~282 MB) passam dos antigos 256 MB
        reset();
        bool ok = true;
        for (uint32_t u = 10000; u < 10009; u++) ok = ok && mkwin(active(u), 1080, 2400) != 0;
        check("sem-teto-global-por-padrao", ok && C.total_mem() > (256ull << 20) && good());
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a, 1080, 2400);
        mkwin(a, 1000, 1000);
        snd(a, cm(w, 0, 0));
        present(w);
        snd(a, mk(kMsgResize, {w, 1080, 2400}));
        check("resize-estoura-cota", errc() == kErrQuota && closing(a) && AL.live() == 6 && C.uid_mem(10000) == 43430400ull);
    }
    {
        const CoreConfig g = {1080, 2400, 60000, 1ull << 40, 30000000ull};
        reset_with(g);
        const int a = active(10000), b = active(10001), c = active(10002);
        check("duas-cabem-no-global", mkwin(a, 1000, 1000) != 0 && mkwin(b, 1000, 1000) != 0 &&
                                          C.total_mem() == 24192000ull);
        snd(c, mk(kMsgCreateWindow, {1000, 1000, 0}));
        check("terceira-estoura-global", errc() == kErrQuota && closing(c) && !closing(a) && !closing(b) && good());
    }
    {
        const CoreConfig q = {1080, 2400, 60000, 600000ull, 0};
        reset_with(q);
        const int a = active(10000);
        const uint32_t wa = mkwin(a);
        mkwin(a);
        bg(wa);
        mkwin(a);
        check("fg-sem-cota", !fg(wa) && errc() == kErrQuota && closing(a) && C.wstate_of(wa) == kWinReclaimed);
    }

    // ---- prazo de resposta ----
    // O prazo so vale depois de FOREGROUND (o app e obrigado a desenhar a geracao nova).
    // FRAME nao liga prazo: app sem nada novo para mostrar nao responde a ele.
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        check("frame-enviado", frame(w, 7, 16666666, 0) && cnt_send(kMsgFrame) == 1 && sends_valid() &&
                                   sendof(kMsgFrame)->msg.v[0] == w && sendof(kMsgFrame)->msg.v[1] == 7 &&
                                   sendof(kMsgFrame)->msg.v[2] == 16666666);
        frame(w, 8, 0, 4 * SEC);
        tick(100 * SEC);
        check("frame-nao-liga-prazo", NA == 0 && !closing(a) && !C.needs_tick());
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        bg(w);
        T = 0;
        fg(w);
        check("fg-liga-o-prazo", C.needs_tick());
        tick(4 * SEC + 900000000ULL);
        check("antes-de-5s", NA == 0);
        tick(5 * SEC);
        check("aviso-em-5s", nk(ActionKind::Unresponsive) == 1 && A[0].client == a && A[0].win == w && !closing(a));
        tick(6 * SEC);
        check("aviso-so-uma-vez", NA == 0);
        tick(14 * SEC);
        check("ate-14s", NA == 0 && !closing(a));
        tick(15 * SEC);
        check("desconecta-em-15s", nk(ActionKind::Close) == 1 && closing(a) && cnt_send(kMsgError) == 0);
        tick(30 * SEC);
        check("fechando-nao-repete", NA == 0);
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        bg(w);
        T = 0;
        fg(w);
        T = 3 * SEC;
        snd(a, cm(w, 1, 0));
        tick(100 * SEC);
        check("commit-zera-o-prazo", NA == 0 && !closing(a) && !C.needs_tick());
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        bg(w);
        check("frame-em-janela-recolhida", !frame(w, 1, 0, 0));
        T = 10 * SEC;
        fg(w);
        tick(14 * SEC);
        check("fg-antes-de-5s", NA == 0);
        tick(15 * SEC);
        check("fg-aviso-em-5s", nk(ActionKind::Unresponsive) == 1);
        T = 12 * SEC;
        snd(a, cm(w, 0, 0));
        check("commit-de-geracao-antiga-devolve", cnt_send(kMsgBufferReleased) == 1);
        tick(25 * SEC);
        check("geracao-antiga-nao-zera-o-prazo", nk(ActionKind::Close) == 1 && closing(a));
    }
    reset();
    {
        const int a = active(10000), b = active(10001);
        const uint32_t wa = mkwin(a), wb = mkwin(b);
        bg(wa);
        bg(wb);
        T = 0;
        fg(wa);
        fg(wb);
        T = SEC;
        snd(b, cm(wb, 1, 0));
        tick(15 * SEC);
        check("so-o-mudo-cai", nk(ActionKind::Close) == 1 && closing(a) && !closing(b));
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        frame(w, 1, 0, 100 * SEC);
        tick(50 * SEC);
        check("relogio-para-tras", NA == 0 && !closing(a));
    }

    // ---- trim ----
    reset();
    {
        int c = -1;
        C.on_connect(10000, T, &c);
        C.on_trim(c);
        drain();
        check("trim-so-ativo", NA == 0);
        snd(c, mk(kMsgHello, {2, 0}));
        C.on_trim(c);
        drain();
        check("trim-enviado", NA == 1 && A[0].msg.type == kMsgTrim && sends_valid());
        C.on_trim(-1);
        C.on_trim(99);
        drain();
        check("trim-indices-invalidos", NA == 0);
    }

    // ---- fuzzer ----
    reset();
    {
        static const uint32_t pool[] = {5, 10000, 10001, 10002, 10003, 10004, 10005};
        bool inv = true;
        for (int step = 0; step < 60000; step++) {
            T += rnd() % (SEC / 3);
            const uint64_t op = rnd() % 16;
            if (op < 2) {
                int c = -1;
                if (C.on_connect(pool[rnd() % (sizeof pool / sizeof pool[0])], T, &c) == ConnectResult::Ok)
                    C.on_message(c, mk(kMsgHello, {2, 0}), T);
            } else if (op < 5) {
                const int c = int(rnd() % kMaxConns);
                size_t nw = 0;
                for (size_t j = 0; j < nid; j++) nw += cls[j] == c;
                if (C.state(c) == CState::Active && nw < 6)
                    C.on_message(c, mk(kMsgCreateWindow, {int64_t(50 + rnd() % 250), int64_t(50 + rnd() % 250), 0}), T);
            } else if (op < 7 && nid) {
                const size_t k = rnd() % nid;
                uint32_t g;
                int p, s;
                uint8_t ow[3];
                if (C.state(cls[k]) == CState::Active && C.win_state(ids[k], &g, &p, &s, ow)) {
                    int b = -1;
                    for (int i = 0; i < 3; i++)
                        if (ow[i] == kOwnApp) { b = i; break; }
                    if (b >= 0) {
                        const int64_t gg = (g > 0 && rnd() % 10 == 0) ? int64_t(g) - 1 : int64_t(g);
                        C.on_message(cls[k], mk(kMsgCommit, {ids[k], gg, b, 0, 0, int64_t(1 + rnd() % 50), int64_t(1 + rnd() % 50), 0}), T);
                    }
                }
            } else if (op == 7 && nid) {
                C.on_present(ids[rnd() % nid]);
            } else if (op == 8 && nid) {
                C.on_background(ids[rnd() % nid]);
            } else if (op == 9 && nid) {
                C.on_snapshot_done(ids[rnd() % nid], T);
            } else if (op == 10 && nid) {
                C.on_foreground(ids[rnd() % nid], T);
            } else if (op == 11 && nid) {
                C.on_frame(ids[rnd() % nid], uint32_t(step), T, T);
            } else if (op == 12 && nid) {
                const size_t k = rnd() % nid;
                if (C.state(cls[k]) == CState::Active)
                    C.on_message(cls[k], mk(kMsgResize, {ids[k], int64_t(50 + rnd() % 250), int64_t(50 + rnd() % 250)}), T);
            } else if (op == 13) {
                C.on_tick(T);
            } else if (op == 14 && nid) {
                const size_t k = rnd() % nid;
                if (C.state(cls[k]) == CState::Active)
                    C.on_message(cls[k], mk(kMsgDestroyWindow, {ids[k]}), T);
            } else if (op == 15) {
                C.on_disconnect(int(rnd() % (kMaxConns + 2)) - 1);
            }
            drain();
            track();
            int to_close[kMaxActions];
            size_t nc = 0;
            for (size_t i = 0; i < NA; i++)
                if (A[i].kind == ActionKind::Close) to_close[nc++] = A[i].client;
            c_closes += nc;
            for (size_t i = 0; i < nc; i++)
                if (rnd() % 2) C.on_disconnect(to_close[i]);
            drain();
            track();
            if (C.overflowed()) inv = false;
            if (step % 10 == 0) inv = inv && good();
        }
        inv = inv && good();
        printf("   fuzzer: %zu copias, %zu recolhimentos, %zu retornos, %zu avisos, %zu fechamentos\n",
               c_snap, c_recl, c_fgs, c_warn, c_closes);
        check("fuzzer-invariantes", inv);
        check("fuzzer-alcanca-o-ciclo", c_snap > 20 && c_recl > 20 && c_fgs > 20 && c_warn > 5);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
