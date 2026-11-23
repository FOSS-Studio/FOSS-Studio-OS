// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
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
static Action A[kMaxActions];
static size_t NA = 0;

static void drain() {
    NA = C.action_count();
    for (size_t i = 0; i < NA; i++) A[i] = C.action(i);
    C.clear_actions();
}
static void reset() { AL.reset(); C = Core(CFG, &AL); T = 0; NA = 0; }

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
static bool present(uint32_t w) { const bool r = C.on_present(w); drain(); return r; }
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
static uint32_t errc() {
    const Action* e = sendof(kMsgError);
    return e ? uint32_t(e->msg.v[0]) : 0;
}
static bool closing(int c) { return C.state(c) == CState::Closing; }
static uint32_t mkwin(int c, int64_t w = 100, int64_t h = 200) {
    snd(c, mk(kMsgCreateWindow, {w, h, 0}));
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == ActionKind::WindowCreated) return A[i].win;
    return 0;
}
static Msg cm(int64_t w, int64_t g, int64_t b) { return mk(kMsgCommit, {w, g, b, 0, 0, 10, 10, 0}); }
static Msg MOVE(int64_t w) { return mk(kMsgMove, {w, 0, 0}); }
static bool S4(uint32_t w, uint32_t eg, int ep, int es, int o0, int o1, int o2) {
    uint32_t g;
    int p, s;
    uint8_t ow[3];
    return C.win_state(w, &g, &p, &s, ow) && g == eg && p == ep && s == es && ow[0] == o0 &&
           ow[1] == o1 && ow[2] == o2;
}
static bool inv() {
    return C.check_invariants() && AL.live() == long(3 * C.total_windows() + C.retired_count()) &&
           AL.doubles() == 0 && !C.overflowed();
}

int main() {
    // ---- criacao ----
    reset();
    {
        const int a = active(10000);
        snd(a, mk(kMsgCreateWindow, {100, 200, 0}));
        check("create-ordem-das-acoes", NA == 2 && A[0].kind == ActionKind::WindowCreated &&
                                            A[1].kind == ActionKind::Send && A[1].msg.type == kMsgWindowBuffers);
        const Action wb = A[1];
        check("buffers-campos", wb.msg.v[0] == 1 && wb.msg.v[1] == 0 && wb.msg.v[2] == 100 &&
                                    wb.msg.v[3] == 200 && wb.msg.v[4] == 448 && wb.msg.v[5] == 3);
        check("tres-handles-distintos", wb.handles[0] && wb.handles[1] && wb.handles[2] &&
                                            wb.handles[0] != wb.handles[1] && wb.handles[1] != wb.handles[2] &&
                                            wb.handles[0] != wb.handles[2]);
        check("tamanho-alocado", AL.live() == 3 && AL.last_bytes() == uint64_t(448) * 200);
        check("mensagem-do-buffers-valida", msg_check(wb.msg, Dir::ToClient));
        check("estado-inicial", S4(1, 0, -1, -1, 0, 0, 0));
        check("inv-criacao", inv());
    }
    reset();
    {
        const int a = active(10000);
        snd(a, mk(kMsgCreateWindow, {64, 10, 0}));
        check("stride-64", sendof(kMsgWindowBuffers)->msg.v[4] == 256);
        snd(a, mk(kMsgCreateWindow, {65, 10, 0}));
        check("stride-65", sendof(kMsgWindowBuffers)->msg.v[4] == 320);
    }

    // ---- commit, mailbox, present ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, cm(w, 0, 0));
        check("commit-0", nk(ActionKind::Apply) == 1 && cnt_send(kMsgBufferReleased) == 0 && S4(w, 0, 0, -1, 1, 0, 0));
        snd(a, cm(w, 0, 1));
        const Action* r = sendof(kMsgBufferReleased);
        check("mailbox-devolve-o-antigo", nk(ActionKind::Apply) == 1 && cnt_send(kMsgBufferReleased) == 1 && r &&
                                              r->msg.v[0] == w && r->msg.v[1] == 0 && r->msg.v[2] == 0 &&
                                              S4(w, 0, 1, -1, 0, 1, 0));
        check("present", present(w) && S4(w, 0, -1, 1, 0, 2, 0) && cnt_send(kMsgBufferReleased) == 0);
        check("present-sem-pendente", !present(w) && NA == 0);
        check("present-janela-inexistente", !present(999));
        snd(a, cm(w, 0, 0));
        check("commit-com-exibido", S4(w, 0, 0, 1, 1, 2, 0));
        present(w);
        const Action* r2 = sendof(kMsgBufferReleased);
        check("present-devolve-o-exibido", r2 && r2->msg.v[2] == 1 && cnt_send(kMsgBufferReleased) == 1 &&
                                               S4(w, 0, -1, 0, 2, 0, 0));
        check("inv-fluxo", inv());
        snd(a, cm(w, 0, 0));
        check("commit-de-buffer-exibido", errc() == kErrNotYours && closing(a));
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, cm(w, 0, 0));
        snd(a, cm(w, 0, 0));
        check("commit-de-buffer-pendente", errc() == kErrNotYours && closing(a));
        reset();
        const int b = active(10000);
        const uint32_t w2 = mkwin(b);
        snd(b, cm(w2, 5, 0));
        check("geracao-futura", errc() == kErrInvalid && closing(b));
    }

    // ---- resize ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, cm(w, 0, 0));
        present(w);
        snd(a, mk(kMsgResize, {w, 50, 60}));
        const Action* nb = sendof(kMsgWindowBuffers);
        check("resize-nova-geracao", nk(ActionKind::Apply) == 1 && A[0].kind == ActionKind::Apply && nb &&
                                         nb->msg.v[1] == 1 && nb->msg.v[2] == 50 && nb->msg.v[3] == 60 &&
                                         nb->msg.v[4] == 256 && S4(w, 1, -1, -1, 0, 0, 0));
        check("resize-aposenta-o-exibido", AL.live() == 4 && C.retired_count() == 1);
        snd(a, cm(w, 0, 1));
        const Action* r = sendof(kMsgBufferReleased);
        check("commit-geracao-antiga-devolvido", C.state(a) == CState::Active && nk(ActionKind::Apply) == 0 &&
                                                     r && r->msg.v[1] == 0 && r->msg.v[2] == 1);
        check("inv-resize", inv());
        snd(a, cm(w, 1, 0));
        present(w);
        check("primeiro-quadro-novo-libera-o-aposentado", AL.live() == 3 && C.retired_count() == 0 && inv());
        // novo resize: o exibido da geracao 1 vira aposentado
        snd(a, mk(kMsgResize, {w, 40, 40}));
        check("segundo-resize", AL.live() == 4 && C.retired_count() == 1 && S4(w, 2, -1, -1, 0, 0, 0));
        snd(a, mk(kMsgResize, {w, 30, 30}));
        check("resize-sem-exibido-novo-nao-acumula", AL.live() == 3 && C.retired_count() == 0 && inv());
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        AL.fail_after(1);
        snd(a, mk(kMsgResize, {w, 50, 60}));
        check("resize-sem-memoria", errc() == kErrQuota && closing(a) && AL.live() == 3 && S4(w, 0, -1, -1, 0, 0, 0));
        bye(a);
        check("desconecta-libera-tudo", AL.live() == 0 && AL.doubles() == 0 && C.total_windows() == 0);
    }
    reset();
    {
        const int a = active(10000);
        AL.fail_after(0);
        snd(a, mk(kMsgCreateWindow, {100, 200, 0}));
        check("create-sem-memoria", errc() == kErrQuota && C.window_count(10000) == 0 && AL.live() == 0);
        reset();
        const int b = active(10000);
        AL.fail_after(2);
        snd(b, mk(kMsgCreateWindow, {100, 200, 0}));
        check("create-falha-no-terceiro", errc() == kErrQuota && AL.live() == 0 && AL.doubles() == 0);
    }

    // ---- destruir e desconectar ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, cm(w, 0, 0));
        present(w);
        snd(a, mk(kMsgResize, {w, 50, 60}));
        check("antes-de-destruir", AL.live() == 4);
        snd(a, mk(kMsgDestroyWindow, {w}));
        check("destroy-libera-tudo", AL.live() == 0 && AL.doubles() == 0 && C.retired_count() == 0);
        reset();
        const int b = active(10000);
        const uint32_t w2 = mkwin(b);
        mkwin(b);
        snd(b, cm(w2, 0, 0));
        present(w2);
        snd(b, mk(kMsgResize, {w2, 50, 60}));
        bye(b);
        check("disconnect-libera-tudo", AL.live() == 0 && AL.doubles() == 0 && C.total_windows() == 0);
    }

    // ---- transacoes ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, mk(kMsgTxnBegin, {}));
        snd(a, cm(w, 0, 0));
        snd(a, MOVE(w));
        check("commit-na-transacao-nao-sai", NA == 0 && S4(w, 0, -1, -1, 0, 0, 0));
        snd(a, mk(kMsgTxnEnd, {}));
        check("end-aplica-o-commit", nk(ActionKind::Apply) == 2 && A[0].group != 0 && A[0].group == A[1].group &&
                                         A[0].msg.type == kMsgCommit && S4(w, 0, 0, -1, 1, 0, 0));
        snd(a, mk(kMsgTxnBegin, {}));
        snd(a, cm(w, 0, 1));
        snd(a, mk(kMsgTxnEnd, {}));
        check("commit-na-transacao-substitui-pendente", cnt_send(kMsgBufferReleased) == 1 &&
                                                            sendof(kMsgBufferReleased)->msg.v[2] == 0 &&
                                                            S4(w, 0, 1, -1, 0, 1, 0));
        check("inv-transacao", inv());
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, mk(kMsgTxnBegin, {}));
        snd(a, cm(w, 0, 1));
        snd(a, cm(w, 0, 1));
        snd(a, mk(kMsgTxnEnd, {}));
        check("mesmo-buffer-duas-vezes-na-transacao", errc() == kErrNotYours && closing(a));
        reset();
        const int b = active(10000);
        const uint32_t w2 = mkwin(b);
        snd(b, mk(kMsgTxnBegin, {}));
        snd(b, cm(w2, 9, 0));
        snd(b, mk(kMsgTxnEnd, {}));
        check("geracao-futura-na-transacao", errc() == kErrInvalid && closing(b));
        reset();
        const int c = active(10000);
        const uint32_t w3 = mkwin(c);
        snd(c, mk(kMsgResize, {w3, 50, 60}));
        snd(c, mk(kMsgTxnBegin, {}));
        snd(c, cm(w3, 0, 0));
        snd(c, mk(kMsgTxnEnd, {}));
        check("geracao-antiga-na-transacao", C.state(c) == CState::Active && nk(ActionKind::Apply) == 0 &&
                                                 cnt_send(kMsgBufferReleased) == 1);
    }

    // ---- isolamento ----
    reset();
    {
        const int a = active(10000), b = active(10001);
        const uint32_t wa = mkwin(a), wb = mkwin(b);
        snd(a, cm(wb, 0, 0));
        check("commit-em-janela-alheia", errc() == kErrNotYours && closing(a) && S4(wb, 0, -1, -1, 0, 0, 0));
        snd(b, cm(wb, 0, 0));
        check("b-continua", nk(ActionKind::Apply) == 1);
        bye(a);
        check("so-libera-os-de-a", AL.live() == 3 && C.window_count(10001) == 1 && wa != wb && inv());
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
