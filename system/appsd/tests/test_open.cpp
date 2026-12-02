// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Regra do OPEN (open.h): quem pode abrir, alvo invalido, alvo ja em primeiro plano.
#include "open.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static const OpenCaller kSys = {true, false};
static const OpenCaller kLauncher = {false, true};
static const OpenCaller kApp = {false, false};

static BgMsg open_msg(uint32_t uid) {
    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = kBgOpen;
    m.uid = uid;
    return m;
}

int main() {
    // quem e quem
    check("uid-0-e-sistema", open_caller(0, false).system);
    check("uid-9999-e-sistema", open_caller(9999, false).system);
    check("uid-10000-nao-e-sistema", !open_caller(10000, false).system);
    check("uid-1009-configuracoes-e-sistema", open_caller(1009, false).system);
    check("serves-home-passa-adiante", open_caller(10001, true).serves_home && !open_caller(10001, false).serves_home);

    // quem pode
    check("sistema-abre", open_decide(kSys, 10001, true, 10002).code == kOpenOk);
    check("launcher-abre", open_decide(kLauncher, 10001, true, 10002).code == kOpenOk);
    check("app-comum-recusado", open_decide(kApp, 10001, true, 10002).code == kOpenDenied);
    check("app-comum-nao-muda-primeiro-plano", !open_decide(kApp, 10001, true, 10002).switch_fg);
    check("app-comum-abrir-o-proprio-recusado", open_decide(kApp, 10002, true, 10002).code == kOpenDenied);

    // alvo
    check("uid-9999-fora-da-faixa", open_decide(kSys, 9999, true, 0).code == kOpenBadUid);
    check("uid-0-fora-da-faixa", open_decide(kSys, 0, true, 0).code == kOpenBadUid);
    check("uid-20000-fora-da-faixa", open_decide(kSys, 20000, true, 0).code == kOpenBadUid);
    check("uid-max-fora-da-faixa", open_decide(kLauncher, 0xFFFFFFFFu, true, 0).code == kOpenBadUid);
    check("uid-10000-na-faixa", open_decide(kSys, 10000, true, 0).code == kOpenOk);
    check("uid-19999-na-faixa", open_decide(kSys, 19999, true, 0).code == kOpenOk);
    check("nao-instalado", open_decide(kSys, 10005, false, 0).code == kOpenNotInstalled);
    check("nao-instalado-nao-troca", !open_decide(kSys, 10005, false, 0).switch_fg);
    check("faixa-vem-antes-de-instalado", open_decide(kSys, 5, false, 0).code == kOpenBadUid);
    check("direito-vem-antes-de-tudo", open_decide(kApp, 5, false, 0).code == kOpenDenied);

    // primeiro plano
    check("abrir-o-que-ja-esta-aceita-sem-trocar", open_decide(kLauncher, 10003, true, 10003).code == kOpenOk &&
                                                       !open_decide(kLauncher, 10003, true, 10003).switch_fg);
    check("abrir-outro-troca", open_decide(kLauncher, 10003, true, 10004).switch_fg);
    check("sem-primeiro-plano-troca", open_decide(kLauncher, 10003, true, 0).switch_fg);

    // open_handle
    {
        BgMsg r;
        bool sw = true;
        check("handle-ok", open_handle(kLauncher, open_msg(10001), true, 10002, &r, &sw) && sw && r.type == kBgOpenResult &&
                               r.uid == 10001 && r.code == kOpenOk && r.kind == 0);
        check("handle-negado-responde-e-nao-derruba", open_handle(kApp, open_msg(10001), true, 10002, &r, &sw) && !sw && r.type == kBgOpenResult &&
                                                          r.uid == 10001 && r.code == kOpenDenied);
        check("handle-uid-ruim-devolve-o-uid", open_handle(kSys, open_msg(77), true, 0, &r, &sw) && r.uid == 77 && r.code == kOpenBadUid && !sw);
        check("handle-nao-instalado", open_handle(kSys, open_msg(10009), false, 0, &r, &sw) && r.code == kOpenNotInstalled && !sw);
        BgMsg b;
        memset(&b, 0, sizeof b);
        b.type = kBgBegin;
        sw = true;
        r.type = 55;
        check("handle-nao-open-derruba", !open_handle(kSys, b, true, 0, &r, &sw) && !sw && r.type == 0 && r.uid == 0 && r.code == 0);
        BgMsg res = open_msg(10001);
        res.type = kBgOpenResult;
        check("handle-open-result-derruba", !open_handle(kSys, res, true, 0, &r, &sw));
        // a resposta sempre codifica
        uint8_t buf[kBgMaxSize];
        size_t n;
        open_handle(kApp, open_msg(0xFFFFFFFFu), true, 0, &r, &sw);
        check("resposta-codifica", bg_encode(r, BgDir::ToClient, buf, sizeof buf, &n) && n == 16);
    }

    // modelo de referencia
    {
        bool ok = true;
        for (int i = 0; i < 200000; i++) {
            OpenCaller c;
            c.system = rnd() & 1;
            c.serves_home = rnd() & 1;
            const uint32_t pick = uint32_t(rnd() % 6);
            const uint32_t t = pick == 0 ? 9999 : pick == 1 ? 10000 : pick == 2 ? 19999 : pick == 3 ? 20000 : uint32_t(rnd());
            const bool inst = rnd() & 1;
            const uint32_t fg = (rnd() % 3 == 0) ? 0 : (rnd() % 2 ? t : uint32_t(10000 + rnd() % 10000));
            uint32_t want;
            if (!c.system && !c.serves_home) want = kOpenDenied;
            else if (t < 10000 || t > 19999) want = kOpenBadUid;
            else if (!inst) want = kOpenNotInstalled;
            else want = kOpenOk;
            const bool want_sw = want == kOpenOk && t != fg;
            const OpenDecision d = open_decide(c, t, inst, fg);
            ok = ok && d.code == want && d.switch_fg == want_sw;
            // idempotencia: depois de trocar, repetir o pedido nao troca
            if (d.switch_fg) ok = ok && !open_decide(c, t, inst, t).switch_fg;
            BgMsg r;
            bool sw;
            ok = ok && open_handle(c, open_msg(t), inst, fg, &r, &sw) && r.code == want && r.uid == t && sw == want_sw;
        }
        check("modelo-de-referencia", ok);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
