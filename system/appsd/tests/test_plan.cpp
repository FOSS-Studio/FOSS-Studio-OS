// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Plano da troca de primeiro plano (plan.h).
#include "plan.h"

#include "../../dds/core.h"  // so as constantes, para conferir que os numeros batem

#include <initializer_list>
#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static bool cmds(const PlanOut& o, std::initializer_list<PlanCmd> want) {
    if (o.n != want.size()) return false;
    uint32_t i = 0;
    for (const PlanCmd& c : want) {
        if (o.cmd[i].op != c.op || o.cmd[i].win != c.win) return false;
        i++;
    }
    return true;
}
#define B(w) PlanCmd{kPlanBackground, w}
#define F(w) PlanCmd{kPlanForeground, w}

int main() {
    PlanOut o;

    // os numeros repetem os do DDS
    check("constantes-do-dds", kPlanTxnMax == kCtlTxnMax && kPlanWinsPerUid == kMaxWindowsPerUid && kPlanMaxWindows == kMaxWindows);
    check("pior-caso-cabe-na-transacao", 2 * kPlanWinsPerUid <= kPlanTxnMax);

    // janelas sem app em primeiro plano
    {
        FgPlan p;
        check("comeca-vazio", p.count() == 0 && p.fg_uid() == 0);
        check("janela-nova-sem-primeiro-plano-nao-manda-nada", p.window_new(1, 10001, &o) && o.n == 0 && p.count() == 1);
        check("janela-de-sistema-fica-fora", p.window_new(2, 1007, &o) && o.n == 0 && p.count() == 1);
        check("uid-20000-fica-fora", p.window_new(3, 20000, &o) && o.n == 0 && p.count() == 1);
        check("repetida-nao-faz-nada", p.window_new(1, 10001, &o) && o.n == 0 && p.count() == 1);
        p.window_gone(99);
        check("gone-desconhecida-ignorada", p.count() == 1);
        p.window_gone(1);
        check("gone-tira", p.count() == 0);
    }

    // a troca
    {
        FgPlan p;
        p.window_new(1, 10001, &o);
        p.window_new(2, 10001, &o);
        p.window_new(3, 10002, &o);
        check("troca-do-nada-so-manda-foreground", p.switch_to(10001, &o) && cmds(o, {F(1), F(2)}) && p.fg_uid() == 10001);
        check("troca-manda-background-depois-foreground", p.switch_to(10002, &o) && cmds(o, {B(1), B(2), F(3)}) && p.fg_uid() == 10002);
        check("trocar-para-o-mesmo-nao-faz-nada", p.switch_to(10002, &o) && o.n == 0 && p.fg_uid() == 10002);
        check("trocar-para-app-sem-janela", p.switch_to(10009, &o) && cmds(o, {B(3)}) && p.fg_uid() == 10009);
        check("janela-nova-do-primeiro-plano-ganha-foreground", p.window_new(7, 10009, &o) && cmds(o, {F(7)}));
    }
    {
        FgPlan p;
        p.window_new(1, 10001, &o);
        p.switch_to(10001, &o);
        check("janela-de-outro-app-fica-quieta", p.window_new(5, 10002, &o) && o.n == 0);
        check("janela-repetida-do-primeiro-plano-nao-repete", p.window_new(1, 10001, &o) && o.n == 0);
        const bool g = p.switch_to(5000, &o);
        check("uid-fora-da-faixa-recusado-sem-mudar", !g && o.n == 0 && p.fg_uid() == 10001);
        check("uid-0-recusado", !p.switch_to(0, &o) && p.fg_uid() == 10001);
        check("uid-20000-recusado", !p.switch_to(20000, &o) && p.fg_uid() == 10001);
        p.window_gone(1);
        check("sai-a-ultima-janela-do-primeiro-plano-e-o-app-segue-nele", p.fg_uid() == 10001);
        check("trocar-depois-do-gone-nao-manda-background-da-janela-morta", p.switch_to(10002, &o) && cmds(o, {F(5)}));
    }
    // clear_windows: esquece as janelas e mantem o app da vez
    {
        FgPlan p;
        p.window_new(1, 10001, &o);
        p.window_new(2, 10002, &o);
        p.switch_to(10001, &o);
        p.clear_windows();
        check("clear-zera-as-janelas-e-mantem-o-primeiro-plano", p.count() == 0 && p.fg_uid() == 10001 && p.windows_of(10001) == 0);
        check("clear-troca-sem-janelas-nao-manda-nada", p.switch_to(10002, &o) && o.n == 0 && p.fg_uid() == 10002);
        check("clear-janela-nova-do-primeiro-plano-ganha-foreground", p.window_new(1, 10002, &o) && cmds(o, {F(1)}));
        FgPlan q;  // tabela cheia volta a aceitar depois do clear
        uint32_t id = 1, uid = 10000;
        for (uint32_t i = 0; i < kPlanMaxWindows; i++) {
            if (!q.window_new(id++, uid, &o)) { uid++; i--; }
        }
        q.clear_windows();
        check("clear-libera-a-tabela-cheia", q.count() == 0 && q.window_new(1, 10000, &o) && q.count() == 1);
    }
    // bordas da faixa de apps e ordem depois de uma janela sair
    {
        FgPlan p;
        check("uid-10000-entra", p.window_new(1, 10000, &o) && p.windows_of(10000) == 1);
        check("uid-19999-entra", p.window_new(2, 19999, &o) && p.windows_of(19999) == 1);
        check("uid-9999-nao-entra", p.window_new(3, 9999, &o) && p.count() == 2);
        check("troca-para-19999", p.switch_to(19999, &o) && cmds(o, {F(2)}));
        check("troca-para-10000", p.switch_to(10000, &o) && cmds(o, {B(2), F(1)}));
    }
    {
        FgPlan p;
        p.window_new(1, 10001, &o);
        p.window_new(2, 10001, &o);
        p.window_new(3, 10001, &o);
        p.window_gone(1);
        check("ordem-se-mantem-depois-de-gone", p.switch_to(10001, &o) && cmds(o, {F(2), F(3)}));
        p.window_gone(2);
        check("ordem-se-mantem-depois-de-outro-gone", p.switch_to(10002, &o) && cmds(o, {B(3)}));
    }
    // id reaproveitado com outro dono
    {
        FgPlan p;
        p.window_new(1, 10001, &o);
        p.window_new(1, 10002, &o);
        check("id-com-novo-dono-nao-duplica", p.count() == 1 && p.windows_of(10001) == 0 && p.windows_of(10002) == 1);
    }

    // limites: 8 por uid, 16 no pior caso
    {
        FgPlan p;
        bool ok = true;
        for (uint32_t i = 0; i < kPlanWinsPerUid; i++) ok = ok && p.window_new(100 + i, 10001, &o);
        check("oito-janelas-por-uid", ok && p.windows_of(10001) == 8);
        check("nona-janela-recusada", !p.window_new(200, 10001, &o) && o.n == 0 && p.windows_of(10001) == 8 && p.count() == 8);
        for (uint32_t i = 0; i < kPlanWinsPerUid; i++) p.window_new(300 + i, 10002, &o);
        p.switch_to(10001, &o);
        check("pior-caso-8-mais-8-sao-16-comandos", p.switch_to(10002, &o) && o.n == 16);
        bool order = true;
        for (uint32_t i = 0; i < 8; i++)
            order = order && o.cmd[i].op == kPlanBackground && o.cmd[i].win == 100 + i && o.cmd[8 + i].op == kPlanForeground &&
                    o.cmd[8 + i].win == 300 + i;
        check("pior-caso-na-ordem-certa", order);
        // um id que some e volta numa janela de outro uid nao fura o limite
        check("janela-que-troca-de-dono-respeita-o-limite", !p.window_new(100, 10002, &o) && p.windows_of(10001) == 8);
    }
    // tabela cheia
    {
        FgPlan p;
        uint32_t id = 1, uid = 10000, put = 0;
        bool full_refused = false;
        while (put < kPlanMaxWindows) {
            if (p.windows_of(uid) >= kPlanWinsPerUid) { uid++; continue; }
            if (!p.window_new(id++, uid, &o)) break;
            put++;
        }
        full_refused = !p.window_new(id, uid + 100, &o) && p.count() == kPlanMaxWindows;
        check("tabela-cheia-recusa-e-nao-muda", full_refused);
        p.window_gone(1);
        check("depois-de-sair-uma-entra-outra", p.window_new(id, uid + 100, &o) && p.count() == kPlanMaxWindows);
    }

    // modelo de referencia: o que o DDS foi mandado fazer concorda com o app da vez
    {
        FgPlan p;
        struct M { uint32_t win, uid; bool used; } m[64];
        memset(m, 0, sizeof m);
        int told[64];  // 0 nunca, 1 foreground, 2 background
        memset(told, 0, sizeof told);
        uint32_t fg = 0;
        bool ok = true;
        for (int i = 0; i < 200000 && ok; i++) {
            const uint32_t slot = uint32_t(rnd() % 64);
            const uint32_t uid = 10000 + uint32_t(rnd() % 6);
            switch (rnd() % 4) {
            case 0:
            case 1: {  // WINDOW_NEW
                if (m[slot].used) break;
                uint32_t have = 0;
                for (auto& w : m) have += w.used && w.uid == uid;
                const bool accepted = p.window_new(slot + 1, uid, &o);
                ok = ok && accepted == (have < kPlanWinsPerUid);
                if (!accepted) { ok = ok && o.n == 0; break; }
                m[slot] = {slot + 1, uid, true};
                told[slot] = 0;
                ok = ok && o.n == (uid == fg ? 1u : 0u);
                if (o.n) { ok = ok && o.cmd[0].op == kPlanForeground && o.cmd[0].win == slot + 1; told[slot] = 1; }
                break;
            }
            case 2:  // WINDOW_GONE
                p.window_gone(slot + 1);
                m[slot].used = false;
                break;
            default: {  // OPEN aceito
                uint32_t exp = 0;
                for (auto& w : m) exp += w.used && (w.uid == fg || w.uid == uid) && uid != fg;
                ok = ok && p.switch_to(uid, &o) && o.n == exp && o.n <= kPlanTxnMax;
                for (uint32_t k = 0; k < o.n; k++) {
                    const uint32_t s = o.cmd[k].win - 1;
                    ok = ok && m[s].used;
                    // BACKGROUND so para janela do app antigo, FOREGROUND so para a do novo
                    ok = ok && (o.cmd[k].op == kPlanBackground ? m[s].uid == fg : m[s].uid == uid);
                    told[s] = o.cmd[k].op == kPlanForeground ? 1 : 2;
                }
                fg = uid;
                break;
            }
            }
            ok = ok && p.fg_uid() == fg;
            // invariante: nenhuma janela de outro app esta marcada como em primeiro plano,
            // e todas as do app da vez estao
            for (int s = 0; s < 64; s++) {
                if (!m[s].used) continue;
                if (m[s].uid == fg) ok = ok && told[s] == 1;
                else ok = ok && told[s] != 1;
            }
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
