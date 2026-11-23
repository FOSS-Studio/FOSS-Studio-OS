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
static const uint64_t MS = 1000000ULL;
static uint64_t T = 0;
static Action A[kMaxActions];
static size_t NA = 0;
static ConnectResult lastr;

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

static int conn(uint32_t uid) {
    int c = -1;
    lastr = C.on_connect(uid, T, &c);
    return lastr == ConnectResult::Ok ? c : -1;
}

static void snd(int c, const Msg& m) { C.on_message(c, m, T); drain(); }
static int active(uint32_t uid) {
    const int c = conn(uid);
    if (c >= 0) snd(c, mk(kMsgHello, {2, 0}));
    return c;
}
static void bye(int c) { C.on_disconnect(c); drain(); }

static size_t nk(ActionKind k) {
    size_t n = 0;
    for (size_t i = 0; i < NA; i++) n += A[i].kind == k;
    return n;
}
static uint32_t errc() {
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == ActionKind::Send && A[i].msg.type == kMsgError) return uint32_t(A[i].msg.v[0]);
    return 0;
}
static bool closing(int c) { return C.state(c) == CState::Closing; }

static Msg MOVE(int64_t w) { return mk(kMsgMove, {w, 0, 0}); }
static Msg CREATE(int64_t w, int64_t h) { return mk(kMsgCreateWindow, {w, h, 0}); }
static Msg COMMIT(int64_t w) { return mk(kMsgCommit, {w, 0, 0, 0, 0, 10, 10, 0}); }

static uint32_t mkwin(int c, int64_t w = 100, int64_t h = 200) {
    snd(c, CREATE(w, h));
    for (size_t i = 0; i < NA; i++)
        if (A[i].kind == ActionKind::WindowCreated) return A[i].win;
    return 0;
}

static uint64_t rs = 0xD1B54A32D192ED03ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static uint32_t owned[kMaxConns][8];
static uint32_t nowned[kMaxConns];
static size_t f_created = 0, f_applied = 0, f_closes = 0;

static void own_add(int c, uint32_t w) {
    if (c >= 0 && c < int(kMaxConns) && nowned[c] < 8) owned[c][nowned[c]++] = w;
}

static void own_del(int c, uint32_t w) {
    if (c < 0 || c >= int(kMaxConns)) return;
    for (uint32_t i = 0; i < nowned[c]; i++)
        if (owned[c][i] == w) {
            owned[c][i] = owned[c][--nowned[c]];
            return;
        }
}

static void account(int* to_close, size_t* nclose) {
    for (size_t i = 0; i < NA; i++) {
        switch (A[i].kind) {
        case ActionKind::WindowCreated: f_created++; own_add(A[i].client, A[i].win); break;
        case ActionKind::WindowDestroyed: own_del(A[i].client, A[i].win); break;
        case ActionKind::Apply: f_applied++; break;
        case ActionKind::Close: f_closes++; to_close[(*nclose)++] = A[i].client; break;
        default: break;
        }
    }
}

// Mensagem do servidor com valores pequenos e validos; adv = id de janela aleatorio.
static Msg gen(uint32_t type, int c, bool adv) {
    const MsgSpec* sp = msg_spec(type, Dir::ToServer);
    Msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    for (uint32_t i = 0; i < sp->nfields; i++) {
        const FieldSpec& f = sp->f[i];
        const uint64_t span = uint64_t(f.max - f.min) + 1;
        m.v[i] = f.min + int64_t(rnd() % (span < 40 ? span : 40));
    }
    if (sp->nfields > 0 && sp->f[0].min == 1 && sp->f[0].max == 0xFFFFFFFFLL) {
        if (adv || c < 0 || nowned[c] == 0) m.v[0] = 1 + int64_t(rnd() % 20);
        else m.v[0] = owned[c][rnd() % nowned[c]];
    }
    if (type == kMsgCreateWindow) {
        m.v[0] = 100 + int64_t(rnd() % 200);
        m.v[1] = 100 + int64_t(rnd() % 200);
        m.v[2] = int64_t(rnd() % 4);
    }
    if (type == kMsgResize) {
        m.v[1] = 100 + int64_t(rnd() % 200);
        m.v[2] = 100 + int64_t(rnd() % 200);
    }
    if (type == kMsgCommit && !adv) {
        uint32_t g;
        int p, s;
        uint8_t ow[3];
        if (C.win_state(uint32_t(m.v[0]), &g, &p, &s, ow)) {
            m.v[kCommitGen] = (rnd() % 12 == 0 && g > 0) ? g - 1 : g;
            int b = 0;
            for (int i = 0; i < 3; i++)
                if (ow[i] == kOwnApp) { b = i; break; }
            m.v[kCommitBuffer] = b;
            m.v[kCommitX] = 0;
            m.v[kCommitY] = 0;
            m.v[kCommitW] = 1 + int64_t(rnd() % 100);
            m.v[kCommitH] = 1 + int64_t(rnd() % 100);
        }
    }
    if (type == kMsgAnimate) {
        if (m.v[kAnimProp] == 2) { m.v[kAnimX] = int64_t(rnd() % 256); m.v[kAnimY] = 0; }
        else if (m.v[kAnimProp] == 3) { m.v[kAnimX] = 1 + int64_t(rnd() % 1000); m.v[kAnimY] = 0; }
        else { m.v[kAnimX] = int64_t(rnd() % 100) - 50; m.v[kAnimY] = int64_t(rnd() % 100) - 50; }
    }
    return m;
}

int main() {
    // ---- tabela de regras ----
    {
        bool ok = true;
        for (size_t i = 0; i < msg_spec_count(); i++) {
            const MsgSpec* s = msg_spec_at(i);
            ok = ok && (core_has_rule(s->type) == (s->dir == Dir::ToServer));
        }
        check("tabela-cobre-todo-tipo-do-servidor", ok && core_rule_count() == 13);
    }

    // ---- conexoes ----
    reset();
    {
        const int a = conn(10000);
        check("app-usa-vaga-de-app", a >= int(kSystemSlots));
        check("app-uma-conexao-por-uid", conn(10000) == -1 && lastr == ConnectResult::UidLimit);
        const int s1 = conn(1000);
        check("sistema-usa-reservada", s1 >= 0 && s1 < int(kSystemSlots));
        check("sistema-4-por-uid", conn(1000) >= 0 && conn(1000) >= 0 && conn(1000) >= 0);
        check("sistema-5a-recusada", conn(1000) == -1 && lastr == ConnectResult::UidLimit);
        check("uid-20000", conn(20000) == -1 && lastr == ConnectResult::BadUid);
        check("uid-19999", conn(19999) >= 0);
        check("uid-9999-e-10000-sao-sistema-e-app", conn(9999) >= 0 && C.conn_count() == 7);
        bye(a);
        check("disconnect-libera", C.conn_count() == 6 && conn(10000) >= 0);
    }
    reset();
    {
        bool ok = true;
        for (uint32_t i = 0; i < kAppSlots; i++) ok = ok && conn(10000 + i) >= int(kSystemSlots);
        check("32-apps-conectam", ok);
        check("app-33-sem-vaga", conn(10032) == -1 && lastr == ConnectResult::NoSlot);
        bool sys = true;
        for (uint32_t u = 1; u <= 4; u++)
            for (int k = 0; k < 4; k++) {
                const int c = conn(u);
                sys = sys && c >= 0 && c < int(kSystemSlots);
            }
        check("sistema-conecta-com-apps-lotados", sys && C.conn_count() == kMaxConns);
        check("tudo-cheio", conn(5) == -1 && lastr == ConnectResult::NoSlot);
        check("invariantes-cheio", C.check_invariants());
    }
    reset();
    {
        for (uint32_t u = 1; u <= 4; u++)
            for (int k = 0; k < 4; k++) conn(u);
        const int s = conn(5);
        check("sistema-usa-vaga-de-app-se-reservadas-cheias", s >= int(kSystemSlots));
        check("app-ainda-conecta", conn(10000) >= int(kSystemSlots));
    }

    // ---- estados ----
    reset();
    {
        const int c = conn(10000);
        snd(c, MOVE(1));
        check("antes-do-hello", errc() == kErrState && nk(ActionKind::Close) == 1 && closing(c));
        snd(c, mk(kMsgHello, {2, 0}));
        check("fechando-ignora", NA == 0);
        bye(c);
        check("disconnect-do-fechando", C.state(c) == CState::Free);
    }
    reset();
    {
        int c = conn(10000);
        snd(c, mk(kMsgHello, {3, 0}));
        check("versao-3", errc() == kErrVersion && closing(c));
        reset();
        c = conn(10000);
        snd(c, mk(kMsgHello, {2, 0}));
        check("welcome", NA == 1 && A[0].kind == ActionKind::Send && A[0].msg.type == kMsgWelcome &&
                             A[0].msg.v[0] == 2 && A[0].msg.v[1] == 0 && A[0].msg.v[2] == 1080 &&
                             A[0].msg.v[3] == 2400 && A[0].msg.v[4] == 60000 && A[0].msg.v[5] == 300 &&
                             A[0].msg.v[6] == 3 && C.state(c) == CState::Active);
        snd(c, mk(kMsgHello, {2, 0}));
        check("hello-duas-vezes", errc() == kErrState);
        reset();
        c = active(1000);
        check("faixa-do-sistema", C.state(c) == CState::Active);
        reset();
        c = conn(10000);
        snd(c, CREATE(10, 10));
        check("create-antes-do-hello", errc() == kErrState);
        reset();
        c = active(10000);
        snd(c, mk(kMsgPong, {1}));
        check("pong-sem-ping", errc() == kErrState);
        reset();
        c = active(10000);
        snd(c, mk(kMsgError, {1}));
        check("mensagem-de-cliente-no-servidor", errc() == kErrInvalid);
        reset();
        c = active(10000);
        snd(c, mk(kMsgCreateWindow, {0, 10, 0}));
        check("campo-invalido", errc() == kErrInvalid);
        reset();
        C.on_message(-1, MOVE(1), 0);
        C.on_message(int(kMaxConns), MOVE(1), 0);
        C.on_message(5, MOVE(1), 0);
        C.on_disconnect(-1);
        C.on_disconnect(5);
        check("indices-invalidos-ignorados", C.action_count() == 0 && C.conn_count() == 0);
    }

    // ---- janelas ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w1 = mkwin(a);
        check("janela-criada", w1 == 1 && nk(ActionKind::WindowCreated) == 1 && C.window_count(10000) == 1 &&
                                   A[0].msg.v[0] == 100 && A[0].msg.v[1] == 200);
        bool ok = true;
        for (int i = 0; i < 7; i++) ok = ok && mkwin(a) != 0;
        check("8-janelas", ok && C.window_count(10000) == 8);
        snd(a, CREATE(10, 10));
        check("nona-janela", errc() == kErrQuota && closing(a));
    }
    reset();
    {
        const int a = active(10000);
        snd(a, CREATE(1081, 10));
        check("largura-maior-que-a-tela", errc() == kErrSize);
        reset();
        const int b = active(10000);
        snd(b, CREATE(10, 2401));
        check("altura-maior-que-a-tela", errc() == kErrSize);
        reset();
        const int c = active(10000);
        check("tela-cheia-ok", mkwin(c, 1080, 2400) == 1);
    }
    reset();
    {
        const int s1 = active(5), s2 = active(5);
        for (int i = 0; i < 4; i++) { mkwin(s1); mkwin(s2); }
        check("8-por-uid-entre-conexoes", C.window_count(5) == 8);
        snd(s1, CREATE(10, 10));
        check("quota-por-uid", errc() == kErrQuota && closing(s1) && !closing(s2));
        bye(s1);
        check("disconnect-destroi-janelas", nk(ActionKind::WindowDestroyed) == 4 && C.window_count(5) == 4);
        check("outra-conexao-continua", mkwin(s2) != 0);
    }
    reset();
    {
        const int a = active(10000), b = active(10001);
        const uint32_t wa = mkwin(a), wb = mkwin(b);
        check("ids-unicos", wa == 1 && wb == 2);
        snd(b, MOVE(wa));
        check("janela-de-outro", errc() == kErrNotYours && closing(b) && !closing(a));
        snd(a, MOVE(wa));
        check("dono-usa", nk(ActionKind::Apply) == 1 && A[0].win == wa && A[0].group == 0);
        snd(a, MOVE(99));
        check("janela-inexistente", errc() == kErrNotYours);
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, mk(kMsgDestroyWindow, {w}));
        check("destroy", nk(ActionKind::WindowDestroyed) == 1 && A[0].win == w && C.window_count(10000) == 0);
        snd(a, MOVE(w));
        check("usar-janela-destruida", errc() == kErrNotYours);
        reset();
        const int b = active(10000);
        for (int i = 0; i < 8; i++) mkwin(b);
        snd(b, mk(kMsgDestroyWindow, {3}));
        check("destroy-libera-cota", mkwin(b) != 0);
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a, 100, 200);
        snd(a, mk(kMsgResize, {w, 50, 60}));
        check("resize", nk(ActionKind::Apply) == 1 && A[0].msg.type == kMsgResize);
        snd(a, mk(kMsgResize, {w, 1081, 60}));
        check("resize-maior-que-a-tela", errc() == kErrSize);
        reset();
        const int b = active(10000);
        const uint32_t w2 = mkwin(b, 100, 200);
        snd(b, mk(kMsgCommit, {w2, 0, 0, 0, 0, 100, 200, 0}));
        check("commit-do-tamanho-da-janela", nk(ActionKind::Apply) == 1);
        snd(b, mk(kMsgCommit, {w2, 0, 0, 1, 0, 100, 10, 0}));
        check("commit-fora-da-janela", errc() == kErrSize);
        reset();
        const int c = active(10000);
        const uint32_t w3 = mkwin(c, 100, 200);
        snd(c, mk(kMsgRequestFrame, {w3}));
        check("request-frame", nk(ActionKind::Apply) == 1);
        snd(c, mk(kMsgReleaseUnused, {w3}));
        check("release-unused", nk(ActionKind::Apply) == 1);
        snd(c, mk(kMsgRequestFrame, {77}));
        check("request-frame-alheio", errc() == kErrNotYours);
    }

    // ---- transacoes ----
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, mk(kMsgTxnBegin, {}));
        check("begin-sem-acao", NA == 0);
        snd(a, COMMIT(w)); snd(a, MOVE(w)); snd(a, mk(kMsgSetOpacity, {w, 100}));
        check("dentro-da-transacao-nada-sai", NA == 0);
        snd(a, mk(kMsgTxnEnd, {}));
        check("end-aplica-tudo", nk(ActionKind::Apply) == 3 && A[0].group != 0 &&
                                     A[0].group == A[1].group && A[1].group == A[2].group &&
                                     A[0].msg.type == kMsgCommit && A[1].msg.type == kMsgMove &&
                                     A[2].msg.type == kMsgSetOpacity);
        const uint32_t g1 = A[0].group;
        snd(a, mk(kMsgTxnBegin, {})); snd(a, MOVE(w)); snd(a, mk(kMsgTxnEnd, {}));
        check("grupos-diferentes", NA == 1 && A[0].group != 0 && A[0].group != g1);
        snd(a, mk(kMsgTxnBegin, {})); snd(a, mk(kMsgTxnEnd, {}));
        check("transacao-vazia", NA == 0 && C.state(a) == CState::Active);
        snd(a, MOVE(w));
        check("fora-de-transacao-grupo-0", NA == 1 && A[0].group == 0);
    }
    reset();
    {
        const int a = active(10000);
        const uint32_t w = mkwin(a);
        snd(a, mk(kMsgTxnBegin, {}));
        for (int i = 0; i < 16; i++) snd(a, MOVE(w));
        snd(a, mk(kMsgTxnEnd, {}));
        check("16-mensagens", nk(ActionKind::Apply) == 16 && C.state(a) == CState::Active);
        snd(a, mk(kMsgTxnBegin, {}));
        for (int i = 0; i < 16; i++) snd(a, MOVE(w));
        snd(a, MOVE(w));
        check("17a-mensagem", errc() == kErrTxnTooBig && closing(a));
    }
    {
        const char* names[] = {"begin-duas-vezes", "end-sem-begin", "create-na-transacao", "resize-na-transacao",
                               "destroy-na-transacao", "request-frame-na-transacao", "hello-na-transacao"};
        for (int k = 0; k < 7; k++) {
            reset();
            const int a = active(10000);
            const uint32_t w = mkwin(a);
            if (k != 1) snd(a, mk(kMsgTxnBegin, {}));
            Msg m = k == 0 ? mk(kMsgTxnBegin, {}) : k == 1 ? mk(kMsgTxnEnd, {}) : k == 2 ? CREATE(10, 10)
                  : k == 3 ? mk(kMsgResize, {w, 10, 10}) : k == 4 ? mk(kMsgDestroyWindow, {w})
                  : k == 5 ? mk(kMsgRequestFrame, {w}) : mk(kMsgHello, {2, 0});
            snd(a, m);
            check(names[k], errc() == kErrState && closing(a));
        }
    }
    reset();
    {
        const int a = active(10000);
        mkwin(a);
        snd(a, mk(kMsgTxnBegin, {}));
        snd(a, MOVE(99));
        check("dono-na-transacao", errc() == kErrNotYours);
        reset();
        const int b = active(10000);
        const uint32_t w = mkwin(b);
        snd(b, mk(kMsgTxnBegin, {}));
        snd(b, MOVE(w));
        bye(b);
        check("disconnect-na-transacao", nk(ActionKind::Apply) == 0 && nk(ActionKind::WindowDestroyed) == 1);
    }

    // ---- taxa ----
    reset();
    {
        const int a = active(10000);
        mkwin(a);
        for (int i = 0; i < 198; i++) snd(a, MOVE(1));
        check("rajada-de-200", C.state(a) == CState::Active);
        snd(a, MOVE(1));
        check("201a-recusada", errc() == kErrQuota && closing(a));
    }
    reset();
    {
        const int a = active(10000);
        mkwin(a);
        for (int i = 0; i < 198; i++) snd(a, MOVE(1));
        T += 10 * MS;
        for (int i = 0; i < 10; i++) snd(a, MOVE(1));
        check("10ms-devolve-10-fichas", C.state(a) == CState::Active);
        snd(a, MOVE(1));
        check("11a-recusada", errc() == kErrQuota);
    }
    reset();
    {
        const int a = active(10000);
        mkwin(a);
        for (int i = 0; i < 5000; i++) { T += MS; snd(a, MOVE(1)); }
        check("1000-por-segundo-sustentado", C.state(a) == CState::Active);
        reset();
        const int b = active(10000);
        mkwin(b);
        int i = 0;
        for (; i < 1000 && !closing(b); i++) { T += MS; snd(b, MOVE(1)); if (!closing(b)) snd(b, MOVE(1)); }
        check("2000-por-segundo-cai", closing(b) && i < 1000 && errc() == kErrQuota);
    }
    reset();
    {
        const int s = active(5);
        mkwin(s);
        for (int i = 0; i < 798; i++) snd(s, MOVE(1));
        check("sistema-rajada-800", C.state(s) == CState::Active);
        snd(s, MOVE(1));
        check("sistema-801a", errc() == kErrQuota);
    }
    reset();
    {
        T = 100 * MS;
        const int a = conn(10000);
        C.on_message(a, mk(kMsgHello, {2, 0}), 0);
        C.on_message(a, CREATE(10, 10), 0);
        for (int i = 0; i < 198; i++) C.on_message(a, MOVE(1), 0);
        check("relogio-para-tras-nao-da-fichas", C.state(a) == CState::Active);
        C.clear_actions();
        C.on_message(a, MOVE(1), 0);
        check("relogio-para-tras-recusa", closing(a));
        C.clear_actions();
    }

    // ---- isolamento ----
    reset();
    {
        const int a = active(10000), b = active(10001);
        const uint32_t wa = mkwin(a), wb = mkwin(b);
        snd(a, MOVE(555));
        check("a-cai", closing(a));
        snd(b, MOVE(wb));
        check("b-nao-e-afetado", nk(ActionKind::Apply) == 1 && C.state(b) == CState::Active);
        bye(a);
        check("so-as-janelas-de-a-somem", nk(ActionKind::WindowDestroyed) == 1 && A[0].win == wa &&
                                              C.window_count(10001) == 1);
        check("invariantes", C.check_invariants() && !C.overflowed());
    }

    // ---- fuzzer ----
    reset();
    {
        static const uint32_t pool[] = {0, 1, 2, 3, 1000, 9999, 10000, 10001, 10002, 19999, 20000};
        static const uint32_t good[] = {kMsgMove, kMsgMove, kMsgMove, kMsgMove, kMsgCommit, kMsgCommit,
                                        kMsgCommit, kMsgCommit, kMsgSetOpacity, kMsgSetOpacity,
                                        kMsgAnimate, kMsgAnimate, kMsgRequestFrame, kMsgRequestFrame,
                                        kMsgReleaseUnused, kMsgResize, kMsgResize, kMsgDestroyWindow};
        static const uint32_t inx[] = {kMsgMove, kMsgSetOpacity, kMsgAnimate, kMsgMove};
        bool inv = true;
        int to_close[kMaxActions];
        for (int step = 0; step < 60000; step++) {
            T += (rnd() % 4) * (MS / 2);
            const uint64_t op = rnd() % 10;
            size_t nc = 0;
            if (op < 2) {
                uint32_t uid = pool[rnd() % (sizeof pool / sizeof pool[0])];
                if (rnd() % 2) uid = 10000 + uint32_t(rnd() % 60);
                int c = -1;
                if (C.on_connect(uid, T, &c) == ConnectResult::Ok && rnd() % 10 < 9)
                    C.on_message(c, mk(kMsgHello, {2, 0}), T);
            } else if (op < 7) {
                const int c = int(rnd() % kMaxConns);
                if (C.state(c) == CState::Active) {
                    uint32_t type = good[rnd() % (sizeof good / sizeof good[0])];
                    if (nowned[c] == 0 || rnd() % 8 == 0) type = kMsgCreateWindow;
                    if (type == kMsgCreateWindow && nowned[c] >= 8) type = kMsgMove;
                    C.on_message(c, gen(type, c, false), T);
                }
            } else if (op < 8) {
                const int c = int(rnd() % kMaxConns);
                if (C.state(c) == CState::Active && nowned[c] > 0) {
                    C.on_message(c, mk(kMsgTxnBegin, {}), T);
                    const int k = 1 + int(rnd() % 5);
                    for (int j = 0; j < k && C.state(c) == CState::Active; j++)
                        C.on_message(c, gen(j == 0 ? uint32_t(kMsgCommit) : inx[rnd() % 4], c, false), T);
                    if (C.state(c) == CState::Active) C.on_message(c, mk(kMsgTxnEnd, {}), T);
                }
            } else if (op < 9) {
                const MsgSpec* sp;
                do { sp = msg_spec_at(rnd() % msg_spec_count()); } while (sp->dir != Dir::ToServer);
                const int c = int(rnd() % (kMaxConns + 2)) - 1;
                C.on_message(c, gen(sp->type, c, true), T);
            } else {
                C.on_disconnect(int(rnd() % (kMaxConns + 2)) - 1);
            }
            if (rnd() % 3 == 0) {
                const int pc = int(rnd() % kMaxConns);
                if (nowned[pc] > 0) C.on_present(owned[pc][rnd() % nowned[pc]]);
            }
            drain();
            account(to_close, &nc);
            for (size_t i = 0; i < nc; i++)
                if (rnd() % 2) C.on_disconnect(to_close[i]);
            drain();
            account(to_close, &nc);
            if (C.overflowed()) inv = false;
            if (step % 10 == 0) inv = inv && C.check_invariants();
        }
        inv = inv && C.check_invariants() && AL.live() == long(3 * C.total_windows() + C.retired_count()) &&
              AL.doubles() == 0;
        printf("   fuzzer: %zu janelas, %zu aplicadas, %zu fechamentos\n", f_created, f_applied, f_closes);
        check("fuzzer-invariantes", inv);
        check("fuzzer-alcanca-janelas-e-apply", f_created > 100 && f_applied > 1000 && f_closes > 100);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
