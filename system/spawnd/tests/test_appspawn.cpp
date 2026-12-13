// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Regras do spawnd (appspawn.h): SPAWN, KILL, EXITED e a tabela do que esta rodando.
#include "appspawn.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static SpMsg msg(uint32_t type, uint32_t uid) {
    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.uid = uid;
    return m;
}

int main() {
    // faixa
    check("faixa-tem-10000-uids", kSpAppCount == 10000);
    check("decide-uid-9999", spawn_decide(9999, true, false) == kSpBadUid);
    check("decide-uid-0", spawn_decide(0, true, false) == kSpBadUid);
    check("decide-uid-20000", spawn_decide(20000, true, false) == kSpBadUid);
    check("decide-uid-max", spawn_decide(0xFFFFFFFFu, true, false) == kSpBadUid);
    check("decide-uid-10000-vale", spawn_decide(10000, true, false) == kSpOk);
    check("decide-uid-19999-vale", spawn_decide(19999, true, false) == kSpOk);
    // ordem: faixa, instalado, rodando
    check("decide-nao-instalado", spawn_decide(10005, false, false) == kSpNotInstalled);
    check("decide-ja-rodando", spawn_decide(10005, true, true) == kSpRunning);
    check("faixa-vem-antes-de-instalado", spawn_decide(5, false, true) == kSpBadUid);
    check("instalado-vem-antes-de-rodando", spawn_decide(10005, false, true) == kSpNotInstalled);

    // spawn_handle
    {
        SpMsg r;
        bool sp = true;
        check("handle-ok", spawn_handle(msg(kSpSpawn, 10001), true, false, &r, &sp) && sp && r.type == kSpResult && r.uid == 10001 &&
                               r.code == kSpOk && r.how == 0 && r.value == 0);
        check("handle-uid-ruim-devolve-o-uid", spawn_handle(msg(kSpSpawn, 77), true, false, &r, &sp) && !sp && r.uid == 77 && r.code == kSpBadUid);
        check("handle-nao-instalado", spawn_handle(msg(kSpSpawn, 10009), false, false, &r, &sp) && !sp && r.code == kSpNotInstalled);
        check("handle-ja-rodando-nao-cria", spawn_handle(msg(kSpSpawn, 10009), true, true, &r, &sp) && !sp && r.code == kSpRunning);
        sp = true;
        r.type = 55;
        check("handle-kill-derruba", !spawn_handle(msg(kSpKill, 10001), true, false, &r, &sp) && !sp && r.type == 0 && r.uid == 0 && r.code == 0);
        check("handle-result-derruba", !spawn_handle(msg(kSpResult, 10001), true, false, &r, &sp));
        check("handle-tipo-0-derruba", !spawn_handle(msg(0, 10001), true, false, &r, &sp));
        uint8_t buf[kSpMaxSize];
        size_t n;
        spawn_handle(msg(kSpSpawn, 0xFFFFFFFFu), true, false, &r, &sp);
        check("resposta-codifica", sp_encode(r, SpDir::ToClient, buf, sizeof buf, &n) && n == 16);
    }

    // kill_handle
    {
        bool k = true;
        check("kill-rodando", kill_handle(msg(kSpKill, 10001), true, &k) && k);
        check("kill-nao-rodando-e-ignorado", kill_handle(msg(kSpKill, 10001), false, &k) && !k);
        check("kill-uid-fora-da-faixa-nunca-mata", kill_handle(msg(kSpKill, 1000), true, &k) && !k);
        check("kill-uid-0-nunca-mata", kill_handle(msg(kSpKill, 0), true, &k) && !k);
        check("kill-uid-20000-nunca-mata", kill_handle(msg(kSpKill, 20000), true, &k) && !k);
        k = true;
        check("kill-spawn-derruba", !kill_handle(msg(kSpSpawn, 10001), true, &k) && !k);
    }

    // state_handle
    {
        bool a = true;
        SpMsg s = msg(kSpSetState, 10001);
        s.state = kSpBackground;
        check("state-rodando-aplica", state_handle(s, true, &a) && a);
        check("state-nao-rodando-e-ignorado", state_handle(s, false, &a) && !a);
        SpMsg s2 = msg(kSpSetState, 1000);
        check("state-uid-de-sistema-nunca-aplica", state_handle(s2, true, &a) && !a);
        SpMsg s3 = msg(kSpSetState, 20000);
        check("state-uid-20000-nunca-aplica", state_handle(s3, true, &a) && !a);
        a = true;
        check("state-kill-derruba", !state_handle(msg(kSpKill, 10001), true, &a) && !a);
        a = true;
        check("state-spawn-derruba", !state_handle(msg(kSpSpawn, 10001), true, &a) && !a);
    }

    // EXITED
    {
        SpMsg m;
        check("exited-saiu", exited_msg(10001, kSpExit, 3, &m) && m.type == kSpExited && m.uid == 10001 && m.how == 0 && m.value == 3 && m.code == 0);
        check("exited-sinal", exited_msg(10001, kSpSignal, 9, &m) && m.how == 1 && m.value == 9);
        check("exited-como-2-recusado", !exited_msg(10001, 2, 0, &m) && m.type == 0 && m.uid == 0 && m.value == 0);
        uint8_t buf[kSpMaxSize];
        size_t n;
        exited_msg(10001, kSpSignal, 9, &m);
        check("exited-codifica", sp_encode(m, SpDir::ToClient, buf, sizeof buf, &n) && n == 20);
    }

    // RunTable
    {
        RunTable t;
        check("tabela-vazia", t.count() == 0 && !t.running(10000));
        check("inicia", t.mark_started(10000) && t.running(10000) && t.count() == 1);
        check("iniciar-de-novo-recusa", !t.mark_started(10000) && t.count() == 1);
        check("outro-uid-nao-roda", !t.running(10001) && !t.running(9999) && !t.running(10002));
        check("ultimo-uid", t.mark_started(19999) && t.running(19999) && t.count() == 2 && !t.running(19998));
        check("fora-da-faixa-recusa", !t.mark_started(9999) && !t.mark_started(20000) && !t.mark_started(0) && t.count() == 2);
        check("fora-da-faixa-nunca-roda", !t.running(0) && !t.running(20000) && !t.running(0xFFFFFFFFu));
        check("termina", t.mark_exited(10000) && !t.running(10000) && t.count() == 1);
        check("terminar-de-novo-recusa", !t.mark_exited(10000) && t.count() == 1);
        check("terminar-o-que-nao-roda-recusa", !t.mark_exited(15000) && t.count() == 1);
        check("pode-iniciar-depois-de-terminar", t.mark_started(10000) && t.count() == 2);
        bool ok = true;
        for (uint32_t u = kSpAppUidFirst; u <= kSpAppUidLast; u++) t.mark_started(u);
        ok = t.count() == kSpAppCount;
        for (uint32_t u = kSpAppUidFirst; u <= kSpAppUidLast; u++) ok = ok && t.running(u) && !t.mark_started(u);
        check("todos-os-10000-rodando", ok);
        for (uint32_t u = kSpAppUidFirst; u <= kSpAppUidLast; u++) ok = ok && t.mark_exited(u);
        check("todos-terminam", ok && t.count() == 0);
    }

    // estado e lista dos que rodam (para o LIVE)
    {
        RunTable t;
        check("estado-de-quem-nao-roda-e-primeiro-plano", t.state_of(10000) == kSpForeground && t.state_of(5) == kSpForeground);
        check("estado-de-quem-nao-roda-recusa", !t.set_state(10000, kSpBackground) && t.state_of(10000) == kSpForeground);
        t.mark_started(10000);
        t.mark_started(10003);
        t.mark_started(19999);
        check("processo-novo-nasce-em-primeiro-plano", t.state_of(10000) == kSpForeground && t.state_of(10003) == kSpForeground);
        check("segundo-plano", t.set_state(10003, kSpBackground) && t.state_of(10003) == kSpBackground && t.state_of(10000) == kSpForeground);
        check("volta-ao-primeiro-plano", t.set_state(10003, kSpForeground) && t.state_of(10003) == kSpForeground);
        check("estado-invalido-recusa", !t.set_state(10003, 2) && t.state_of(10003) == kSpForeground);
        check("estado-fora-da-faixa-recusa", !t.set_state(9999, kSpBackground) && !t.set_state(20000, kSpBackground));
        t.set_state(10003, kSpBackground);
        t.set_state(19999, kSpBackground);
        check("estado-no-ultimo-uid", t.state_of(19999) == kSpBackground && t.state_of(10000) == kSpForeground);
        t.mark_exited(10003);
        t.mark_started(10003);
        check("estado-zera-quando-o-app-morre", t.state_of(10003) == kSpForeground && t.state_of(19999) == kSpBackground);
        check("lista-do-primeiro", t.next_running(0) == 10000 && t.next_running(10000) == 10000 && t.next_running(9999) == 10000);
        check("lista-do-seguinte", t.next_running(10001) == 10003 && t.next_running(10004) == 19999);
        check("lista-do-ultimo", t.next_running(19999) == 19999 && t.next_running(20000) == 0 && t.next_running(0xFFFFFFFFu) == 0);
        uint32_t seen[4], k = 0;
        for (uint32_t u = t.next_running(0); u != 0 && k < 4; u = t.next_running(u + 1)) seen[k++] = u;
        check("lista-percorre-todos-em-ordem", k == 3 && seen[0] == 10000 && seen[1] == 10003 && seen[2] == 19999);
        RunTable v;
        check("lista-vazia", v.next_running(0) == 0);
    }

    // modelo de referencia: o spawnd inteiro contra uma lista simples
    {
        RunTable t;
        static bool model[kSpAppCount];
        memset(model, 0, sizeof model);
        uint32_t cnt = 0;
        bool ok = true;
        for (int i = 0; i < 300000 && ok; i++) {
            const uint32_t pick = uint32_t(rnd() % 5);
            // uids concentrados em poucos valores para repetir; as bordas e o fora da faixa aparecem
            const uint32_t uid = pick == 0 ? 9999 : pick == 1 ? 20000 : pick == 2 ? 10000 + uint32_t(rnd() % 8) : pick == 3 ? 19999 - uint32_t(rnd() % 4) : uint32_t(rnd());
            const bool in_range = uid >= 10000 && uid <= 19999;
            const bool installed = rnd() & 1;
            const bool running = t.running(uid);
            ok = ok && running == (in_range && model[uid - 10000]);
            switch (rnd() % 3) {
            case 0: {  // SPAWN
                SpMsg r = msg(0, 0);
                bool sp = false;
                ok = ok && spawn_handle(msg(kSpSpawn, uid), installed, running, &r, &sp);
                uint32_t want = !in_range ? kSpBadUid : !installed ? kSpNotInstalled : running ? kSpRunning : kSpOk;
                ok = ok && r.code == want && r.uid == uid && sp == (want == kSpOk);
                if (sp) {  // o spawnd criou o processo
                    ok = ok && in_range;
                    if (in_range) {
                        ok = ok && t.mark_started(uid);
                        model[uid - 10000] = true;
                        cnt++;
                    }
                }
                break;
            }
            case 1: {  // KILL (o app morre e o spawnd avisa)
                bool k = false;
                ok = ok && kill_handle(msg(kSpKill, uid), running, &k) && k == (in_range && model[uid - 10000]);
                if (k) {
                    ok = ok && t.mark_exited(uid);
                    model[uid - 10000] = false;
                    cnt--;
                }
                break;
            }
            default: {  // o app termina sozinho
                const bool had = in_range && model[uid - 10000];
                ok = ok && t.mark_exited(uid) == had;
                if (had) {
                    model[uid - 10000] = false;
                    cnt--;
                }
            }
            }
            ok = ok && t.count() == cnt;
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
