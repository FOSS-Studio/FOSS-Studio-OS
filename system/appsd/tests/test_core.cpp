// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "core.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

struct Ev {
    enum K { ToClient, Drop, ToSpawnd, Fg, Log } k;
    ConnId c;
    BgMsg b;
    SpMsg s;
    PlanOut p;
    std::string text;
};

struct Env : CoreEnv {
    std::vector<Ev> ev;
    bool installed[20000];
    uint8_t declared[20000];
    bool spawnd_up = true;
    uint32_t home = 0;   // uid que e o launcher agora (0 = nenhum)
    int home_asks = 0;   // quantas vezes o core perguntou
    bool auto_home = false;  // o core pode abrir o launcher sozinho (so os testes disso ligam)
    uint32_t lookup_hides = 0;  // app_lookup nega este uid (sumiu entre uma pergunta e outra)
    int home_app_asks = 0;
    int64_t clock_ms = 100000;  // o relogio do teste
    int list_asks = 0;   // quantas vezes pediu o proximo app
    uint32_t bad_next = 0;  // != 0: app_next responde com este uid (um registro mentiroso)
    Env() {
        memset(installed, 0, sizeof installed);
        memset(declared, 0, sizeof declared);
    }
    bool app_lookup(uint32_t uid, AppMeta* out) override {
        if (uid >= 20000 || !installed[uid] || uid == lookup_hides) return false;
        out->bg_declared = declared[uid];
        return true;
    }
    bool is_home(uint32_t uid) override { home_asks++; return home != 0 && uid == home; }
    bool home_app(uint32_t* uid) override {
        home_app_asks++;
        if (!auto_home || home == 0 || home >= 20000 || !installed[home]) return false;
        *uid = home;
        return true;
    }
    int64_t now_ms() override { return clock_ms; }
    bool app_next(uint32_t after, uint32_t* uid, char* name, size_t cap) override {
        list_asks++;
        if (bad_next) { *uid = bad_next; snprintf(name, cap, "ruim"); return true; }
        for (uint32_t u = after + 1; u < 20000; u++) {
            if (!installed[u]) continue;
            *uid = u;
            snprintf(name, cap, "app%u", unsigned(u));
            return true;
        }
        return false;
    }
    void send_client(ConnId c, const BgMsg& m) override { Ev e{}; e.k = Ev::ToClient; e.c = c; e.b = m; ev.push_back(e); }
    void drop_client(ConnId c) override { Ev e{}; e.k = Ev::Drop; e.c = c; ev.push_back(e); }
    bool send_spawnd(const SpMsg& m) override {
        if (!spawnd_up) return false;
        Ev e{}; e.k = Ev::ToSpawnd; e.s = m; ev.push_back(e);
        return true;
    }
    void fg_commands(const PlanOut& p) override { Ev e{}; e.k = Ev::Fg; e.p = p; ev.push_back(e); }
    void log(const char* l) override { Ev e{}; e.k = Ev::Log; e.text = l; ev.push_back(e); }

    size_t count(Ev::K k) const {
        size_t n = 0;
        for (auto& e : ev) n += e.k == k;
        return n;
    }
    // Ultimo OPEN_RESULT enviado a c, ou nullptr
    const Ev* open_result(ConnId c) const {
        for (size_t i = ev.size(); i-- > 0;)
            if (ev[i].k == Ev::ToClient && ev[i].c == c && ev[i].b.type == kBgOpenResult) return &ev[i];
        return nullptr;
    }
    // Ultimo BG_RESULT enviado a c: code, ou 0xFFFF se nao houve
    uint32_t bg_code(ConnId c) const {
        for (size_t i = ev.size(); i-- > 0;)
            if (ev[i].k == Ev::ToClient && ev[i].c == c && ev[i].b.type == kBgResult) return ev[i].b.code;
        return 0xFFFF;
    }
    size_t drops_of(ConnId c) const {
        size_t n = 0;
        for (auto& e : ev) n += e.k == Ev::Drop && e.c == c;
        return n;
    }
    size_t spawn_msgs(uint32_t type, uint32_t uid) const {
        size_t n = 0;
        for (auto& e : ev) n += e.k == Ev::ToSpawnd && e.s.type == type && e.s.uid == uid;
        return n;
    }
    bool logged(const char* part) const {
        for (auto& e : ev)
            if (e.k == Ev::Log && e.text.find(part) != std::string::npos) return true;
        return false;
    }
};

static BgMsg open_msg(uint32_t uid) { BgMsg m{}; m.type = kBgOpen; m.uid = uid; return m; }
static BgMsg list_msg(uint32_t after) { BgMsg m{}; m.type = kBgList; m.uid = after; return m; }
static BgMsg begin_msg(uint32_t kind) { BgMsg m{}; m.type = kBgBegin; m.kind = kind; return m; }
static BgMsg end_msg(uint32_t kind) { BgMsg m{}; m.type = kBgEnd; m.kind = kind; return m; }
static SpMsg spawn_ok(uint32_t uid, uint32_t code = kSpOk) { SpMsg m{}; m.type = kSpResult; m.uid = uid; m.code = code; return m; }
static SpMsg exited_how_msg(uint32_t uid, uint32_t how, uint32_t value) { SpMsg m{}; m.type = kSpExited; m.uid = uid; m.how = how; m.value = value; return m; }
static SpMsg live_msg(uint32_t uid, uint32_t state) { SpMsg m{}; m.type = kSpLive; m.uid = uid; m.state = state; return m; }
static SpMsg exited_msg(uint32_t uid) { SpMsg m{}; m.type = kSpExited; m.uid = uid; m.how = kSpExit; m.value = 0; return m; }

constexpr uint32_t SYS = 0;      // root
constexpr uint32_t LAUNCHER = 10001;
constexpr uint32_t A = 10010, B = 10011;

int main() {
    {  // OPEN de app parado: pede o SPAWN, responde quando o resultado chega
        Env env;
        env.installed[A] = true;
        AppsCore core(env);
        core.client_message(7, SYS, open_msg(A));
        check("open-pede-spawn", env.spawn_msgs(kSpSpawn, A) == 1 && core.state_of(A) == AppState::Starting);
        check("open-sem-resposta-ainda", env.open_result(7) == nullptr && core.fg_uid() == 0);
        core.spawnd_message(spawn_ok(A));
        const Ev* r = env.open_result(7);
        check("open-resposta-0", r && r->b.code == kOpenOk && r->b.uid == A);
        check("open-app-roda-e-vai-ao-primeiro-plano", core.state_of(A) == AppState::Running && core.fg_uid() == A);
        check("open-set-state-primeiro-plano", env.spawn_msgs(kSpSetState, A) == 1);
    }
    {  // spawnd recusa
        for (uint32_t code : {kSpBadUid, kSpNotInstalled, kSpFailed}) {
            Env env;
            env.installed[A] = true;
            AppsCore core(env);
            core.client_message(7, SYS, open_msg(A));
            core.spawnd_message(spawn_ok(A, code));
            const Ev* r = env.open_result(7);
            check("spawn-recusado-responde-4", r && r->b.code == kOpenFailed);
            check("spawn-recusado-limpa", core.state_of(A) == AppState::None && core.fg_uid() == 0 && core.app_count() == 0);
        }
    }
    {  // regras do OPEN vindas de open.h
        Env env;
        env.installed[A] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(5));
        check("uid-fora-da-faixa-2", env.open_result(1) && env.open_result(1)->b.code == kOpenBadUid);
        core.client_message(2, SYS, open_msg(B));
        check("nao-instalado-3", env.open_result(2) && env.open_result(2)->b.code == kOpenNotInstalled);
        core.client_message(3, LAUNCHER, open_msg(A));
        check("app-comum-nega-1", env.open_result(3) && env.open_result(3)->b.code == kOpenDenied && env.spawn_msgs(kSpSpawn, A) == 0);
        check("negado-nao-derruba", env.count(Ev::Drop) == 0);
        env.home = LAUNCHER;
        core.client_message(4, LAUNCHER, open_msg(A));
        check("launcher-pode", env.spawn_msgs(kSpSpawn, A) == 1);
        core.client_message(5, 30000, open_msg(A));
        check("uid-fora-de-qualquer-faixa-derruba", env.count(Ev::Drop) == 1);
        // o launcher e perguntado a cada OPEN: trocar ou revogar vale no pedido seguinte
        env.installed[10002] = true;
        env.home = 10002;
        core.client_message(9, LAUNCHER, open_msg(10002));
        check("launcher-trocado-o-antigo-perde-o-direito", env.open_result(9) && env.open_result(9)->b.code == kOpenDenied);
        core.client_message(10, 10002, open_msg(B));  // B nao esta instalado: passar do direito e parar no 3
        check("launcher-trocado-o-novo-ganha", env.open_result(10) && env.open_result(10)->b.code == kOpenNotInstalled);
        env.home = 0;
        core.client_message(11, 10002, open_msg(A));
        check("sem-launcher-ninguem-de-app-abre", env.open_result(11) && env.open_result(11)->b.code == kOpenDenied);
        const int asks = env.home_asks;
        core.client_message(12, SYS, open_msg(A));
        core.client_message(13, 1002, open_msg(A));
        check("uid-de-sistema-nem-pergunta-pelo-launcher", env.home_asks == asks);
        check("pedido-de-app-pergunta-uma-vez", (core.client_message(14, LAUNCHER, open_msg(A)), env.home_asks == asks + 1));
        core.client_message(6, SYS, begin_msg(0));
        core.client_message(8, SYS, BgMsg{kBgResult, 0, 0, 0, {}});
        check("bg-de-sistema-e-tipo-errado-derrubam", env.count(Ev::Drop) == 3);
    }
    {  // sem spawnd
        Env env;
        env.installed[A] = true;
        env.spawnd_up = false;
        AppsCore core(env);
        core.client_message(7, SYS, open_msg(A));
        check("sem-spawnd-responde-4", env.open_result(7) && env.open_result(7)->b.code == kOpenFailed && core.app_count() == 0);
    }
    {  // app rodando: troca na hora, BACKGROUND/FOREGROUND e SET_STATE
        Env env;
        env.installed[A] = env.installed[B] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.window_new(100, A);  // do app da vez: FOREGROUND
        core.client_message(2, SYS, open_msg(B));
        core.spawnd_message(spawn_ok(B));
        check("b-vai-ao-primeiro-plano", core.fg_uid() == B && env.open_result(2)->b.code == kOpenOk);
        bool bg_for_100 = false;
        for (auto& e : env.ev)
            if (e.k == Ev::Fg)
                for (uint32_t i = 0; i < e.p.n; i++) bg_for_100 = bg_for_100 || (e.p.cmd[i].op == kPlanBackground && e.p.cmd[i].win == 100);
        check("janela-do-antigo-vai-para-segundo-plano", bg_for_100);
        check("set-state-antigo-segundo-plano", env.spawn_msgs(kSpSetState, A) == 2 /* fg e depois bg */);
        const size_t before = env.ev.size();
        core.client_message(3, SYS, open_msg(A));  // A ja roda: troca na hora
        check("volta-para-a-na-hora", core.fg_uid() == A && env.open_result(3) && env.open_result(3)->b.code == kOpenOk && env.ev.size() > before);
        core.client_message(4, SYS, open_msg(A));
        check("open-do-que-ja-esta-na-frente", core.fg_uid() == A && env.open_result(4)->b.code == kOpenOk);
    }
    {  // OPEN de uid 0 por um uid de sistema = ir ao inicio (a barra)
        Env env;
        env.installed[A] = env.installed[B] = true;
        env.home = A;
        env.auto_home = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(B));
        core.spawnd_message(spawn_ok(B));
        core.client_message(2, SYS, open_msg(0));
        core.spawnd_message(spawn_ok(A));
        check("open-0-vai-ao-inicio", core.fg_uid() == A && env.open_result(2) && env.open_result(2)->b.code == kOpenOk);
        core.client_message(3, B, open_msg(0));
        check("app-nao-usa-open-0", core.fg_uid() == A && (!env.open_result(3) || env.open_result(3)->b.code != kOpenOk));
    }

    {  // o ultimo OPEN vence
        Env env;
        env.installed[A] = env.installed[B] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.client_message(2, SYS, open_msg(B));
        core.spawnd_message(spawn_ok(A));
        check("a-pronto-mas-b-foi-pedido-depois", core.fg_uid() == 0 && core.state_of(A) == AppState::Running);
        check("a-responde-0-sem-ir-para-a-frente", env.open_result(1) && env.open_result(1)->b.code == kOpenOk);
        core.spawnd_message(spawn_ok(B));
        check("b-vai-para-a-frente", core.fg_uid() == B);
    }
    {  // OPEN de app que ja roda cancela o pedido anterior ainda em criacao
        Env env;
        constexpr uint32_t C = 10012;
        env.installed[A] = env.installed[B] = env.installed[C] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(B));
        core.spawnd_message(spawn_ok(B));
        core.client_message(2, SYS, open_msg(C));
        core.spawnd_message(spawn_ok(C));  // fg = C, B rodando
        core.client_message(3, SYS, open_msg(A));  // A em criacao
        core.client_message(4, SYS, open_msg(B));  // B ja roda: vai para a frente agora
        check("b-na-frente", core.fg_uid() == B);
        core.spawnd_message(spawn_ok(A));
        check("a-pronto-depois-nao-toma-a-frente", core.fg_uid() == B && core.state_of(A) == AppState::Running &&
                                                       env.open_result(3)->b.code == kOpenOk);
    }
    {  // SPAWN_RESULT fora de hora nao muda nada
        Env env;
        env.installed[A] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        const size_t before = env.ev.size();
        core.spawnd_message(spawn_ok(A, kSpFailed));
        check("resultado-de-app-que-roda-ignorado", core.state_of(A) == AppState::Running && core.fg_uid() == A);
        check("resultado-fora-de-hora-registrado", env.logged("nao esta sendo criado") && env.ev.size() == before + 1);
    }
    {  // dois OPEN do mesmo app: um SPAWN, duas respostas
        Env env;
        env.installed[A] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.client_message(2, SYS, open_msg(A));
        check("um-spawn-so", env.spawn_msgs(kSpSpawn, A) == 1);
        core.spawnd_message(spawn_ok(A));
        check("duas-respostas", env.open_result(1) && env.open_result(2) && env.open_result(1)->b.code == kOpenOk);
        // cliente que some antes do resultado: nao recebe nada
        Env env2;
        env2.installed[A] = true;
        AppsCore c2(env2);
        c2.client_message(1, SYS, open_msg(A));
        c2.client_message(2, SYS, open_msg(A));
        c2.client_gone(1);
        c2.spawnd_message(spawn_ok(A));
        check("cliente-que-saiu-nao-recebe", env2.open_result(1) == nullptr && env2.open_result(2) != nullptr);
        // fila cheia
        Env env3;
        env3.installed[A] = true;
        AppsCore c3(env3);
        for (ConnId c = 1; c <= kCoreWaiters + 1; c++) c3.client_message(c, SYS, open_msg(A));
        check("fila-cheia-responde-4", env3.open_result(kCoreWaiters + 1) && env3.open_result(kCoreWaiters + 1)->b.code == kOpenFailed);
        c3.spawnd_message(spawn_ok(A));
        check("fila-cheia-os-outros-recebem-0", env3.open_result(1)->b.code == kOpenOk && env3.open_result(kCoreWaiters)->b.code == kOpenOk);
    }
    {  // resultado do spawnd que ninguem esperava
        Env env;
        AppsCore core(env);
        core.spawnd_message(spawn_ok(A));
        check("resultado-sem-pedido-so-registra", core.app_count() == 0 && env.logged("nao esta sendo criado"));
        core.spawnd_message(exited_msg(A));
        check("exited-de-desconhecido-ignorado", core.app_count() == 0);
        SpMsg weird{};
        weird.type = 999;
        core.spawnd_message(weird);
        check("tipo-estranho-ignorado", core.app_count() == 0);
    }
    {  // SPAWN_RESULT 4: o app ja existia
        Env env;
        env.installed[A] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A, kSpRunning));
        check("codigo-4-conta-como-rodando", core.state_of(A) == AppState::Running && env.open_result(1)->b.code == kOpenOk && core.fg_uid() == A);
    }
    {  // LIVE: o appsd reiniciou e o spawnd conta o que ja roda
        Env env;
        env.installed[A] = env.installed[B] = true;
        env.declared[A] = 1;
        AppsCore core(env);
        core.spawnd_message(live_msg(A, kSpForeground));
        check("live-adota-em-primeiro-plano", core.state_of(A) == AppState::Running && core.app_count() == 1 && core.fg_uid() == A);
        check("live-nao-pede-spawn", env.spawn_msgs(kSpSpawn, A) == 0 && env.spawn_msgs(kSpKill, A) == 0);
        check("live-loga-a-adocao", env.logged("app 10010 adotado (primeiro plano)"));
        core.spawnd_message(live_msg(B, kSpBackground));
        check("live-segundo-plano-adota-sem-tomar-a-frente", core.state_of(B) == AppState::Running && core.fg_uid() == A);
        check("live-loga-segundo-plano", env.logged("app 10011 adotado (segundo plano)"));
        // OPEN de app adotado responde na hora, sem criar processo
        core.client_message(7, SYS, open_msg(A));
        const Ev* r = env.open_result(7);
        check("live-open-do-adotado-responde-ok", r && r->b.code == kOpenOk && env.spawn_msgs(kSpSpawn, A) == 0);
        core.client_message(8, SYS, open_msg(B));
        r = env.open_result(8);
        check("live-open-do-adotado-em-segundo-plano-ok-e-vai-para-a-frente", r && r->b.code == kOpenOk && env.spawn_msgs(kSpSpawn, B) == 0 && core.fg_uid() == B);
        check("live-troca-de-plano-avisa-o-spawnd", env.spawn_msgs(kSpSetState, A) >= 1 && env.spawn_msgs(kSpSetState, B) >= 1);
        // o fim do app adotado limpa o estado
        core.spawnd_message(exited_msg(A));
        check("live-fim-do-adotado-limpa", core.state_of(A) == AppState::None && core.app_count() == 1);
    }
    {  // trabalho em segundo plano do adotado segue a declaracao do manifesto
        Env env;
        env.installed[A] = env.installed[B] = true;
        env.declared[A] = 1;
        AppsCore core(env);
        core.spawnd_message(live_msg(A, kSpForeground));
        core.spawnd_message(live_msg(B, kSpForeground));
        core.client_message(9, A, begin_msg(kBgAudio));
        check("live-adotado-guarda-o-que-declarou", env.bg_code(9) == kBgNotAllowed || env.bg_code(9) == kBgOk);
        Env e2;
        e2.installed[A] = e2.installed[B] = true;
        e2.declared[A] = 1;
        AppsCore c2(e2);
        c2.spawnd_message(live_msg(A, kSpForeground));
        c2.client_message(9, A, begin_msg(kBgAudio));
        check("live-adotado-no-primeiro-plano-begin-ok", e2.bg_code(9) == kBgOk);
        c2.spawnd_message(live_msg(B, kSpBackground));
        c2.client_message(10, B, begin_msg(kBgAudio));
        check("live-adotado-sem-declaracao-recusa", e2.bg_code(10) == kBgNotDeclared);
    }
    {  // LIVE de app nao instalado: morto, nao adotado
        Env env;
        AppsCore core(env);
        core.spawnd_message(live_msg(A, kSpForeground));
        check("live-nao-instalado-nao-entra", core.state_of(A) == AppState::None && core.app_count() == 0 && core.fg_uid() == 0);
        check("live-nao-instalado-leva-kill", env.spawn_msgs(kSpKill, A) == 1);
        check("live-nao-instalado-loga", env.logged("app 10010 vivo mas nao instalado: morto"));
    }
    {  // LIVE com spawnd caido ao enviar o KILL nao derruba nada
        Env env;
        env.spawnd_up = false;
        AppsCore core(env);
        core.spawnd_message(live_msg(A, kSpForeground));
        check("live-kill-sem-spawnd-nao-quebra", core.app_count() == 0 && env.spawn_msgs(kSpKill, A) == 0);
    }
    {  // dois em primeiro plano: o ultimo fica, o outro vai para segundo plano
        Env env;
        env.installed[A] = env.installed[B] = true;
        AppsCore core(env);
        core.spawnd_message(live_msg(A, kSpForeground));
        core.spawnd_message(live_msg(B, kSpForeground));
        check("live-dois-no-primeiro-plano-o-ultimo-fica", core.fg_uid() == B);
        check("live-o-que-perdeu-a-frente-vai-para-segundo-plano", env.spawn_msgs(kSpSetState, A) >= 1);
    }
    {  // app que o appsd ja conhece fica como esta (spawnd que voltou)
        Env env;
        env.installed[A] = true;
        AppsCore core(env);
        core.client_message(7, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        const size_t before = env.ev.size();
        core.spawnd_message(live_msg(A, kSpBackground));
        check("live-de-app-conhecido-ignora", core.app_count() == 1 && core.fg_uid() == A && env.ev.size() == before);
        Env e2;
        e2.installed[A] = true;
        AppsCore c2(e2);
        c2.client_message(7, SYS, open_msg(A));  // criando (Starting), sem o resultado ainda
        c2.spawnd_message(live_msg(A, kSpForeground));
        check("live-de-app-sendo-criado-ignora", c2.state_of(A) == AppState::Starting && c2.app_count() == 1);
        c2.spawnd_message(spawn_ok(A, kSpRunning));
        check("live-e-depois-o-resultado-4-continua-valendo", c2.state_of(A) == AppState::Running && e2.open_result(7) && e2.open_result(7)->b.code == kOpenOk);
    }
    {  // uids de fora da faixa e tabela cheia
        Env env;
        AppsCore core(env);
        for (uint32_t u : {0u, 1u, 9999u, 20000u, 0xFFFFFFFFu}) core.spawnd_message(live_msg(u, kSpForeground));
        check("live-fora-da-faixa-ignorado", core.app_count() == 0 && env.spawn_msgs(kSpKill, 9999) == 0 && env.logged("fora da faixa"));
        Env e2;
        for (uint32_t u = 10000; u < 10000 + 70; u++) e2.installed[u] = true;
        AppsCore c2(e2);
        for (uint32_t u = 10000; u < 10000 + 70; u++) c2.spawnd_message(live_msg(u, kSpBackground));
        check("live-tabela-cheia-adota-ate-o-limite", c2.app_count() == kCoreMaxApps && e2.logged("tabela de apps cheia, app vivo nao adotado"));
        check("live-tabela-cheia-nao-mata-os-que-nao-coube", e2.spawn_msgs(kSpKill, 10069) == 0);
    }
    {  // texto do fim do app
        char t[96];
        describe_exit(kSpExit, 0, t, sizeof t);
        check("fim-codigo-0", strcmp(t, "saiu com codigo 0") == 0);
        describe_exit(kSpExit, 3, t, sizeof t);
        check("fim-codigo-3", strcmp(t, "saiu com codigo 3") == 0);
        describe_exit(kSpSignal, SIGSYS, t, sizeof t);
        check("fim-sigsys", strstr(t, "SIGSYS") && strstr(t, "seccomp"));
        describe_exit(kSpSignal, SIGKILL, t, sizeof t);
        check("fim-sigkill", strstr(t, "SIGKILL") && strstr(t, "memoria"));
        describe_exit(kSpSignal, SIGSEGV, t, sizeof t);
        check("fim-sigsegv", strstr(t, "SIGSEGV") != nullptr);
        describe_exit(kSpSignal, SIGABRT, t, sizeof t);
        check("fim-sigabrt", strstr(t, "SIGABRT") != nullptr);
        describe_exit(kSpSignal, SIGTERM, t, sizeof t);
        check("fim-sigterm", strstr(t, "SIGTERM") != nullptr);
        describe_exit(kSpSignal, 50, t, sizeof t);
        check("fim-sinal-desconhecido", strcmp(t, "morto pelo sinal 50") == 0);
        describe_exit(kSpExit, 31, t, sizeof t);
        check("fim-codigo-31-nao-e-sinal", strcmp(t, "saiu com codigo 31") == 0);
        char tiny[8];
        describe_exit(kSpSignal, SIGSYS, tiny, sizeof tiny);
        check("fim-buffer-pequeno-termina-em-zero", strlen(tiny) == 7);
        describe_exit(kSpSignal, SIGSYS, tiny, 0);
        check("fim-buffer-zero-nao-escreve", strlen(tiny) == 7);
    }
    {  // o log do EXITED diz como o app terminou
        Env env;
        env.installed[A] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.spawnd_message(exited_how_msg(A, kSpSignal, SIGSYS));
        check("exited-sigsys-vai-para-o-log", env.logged("app 10010 terminou: morto por SIGSYS") && core.app_count() == 0);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.spawnd_message(exited_how_msg(A, kSpExit, 5));
        check("exited-codigo-vai-para-o-log", env.logged("app 10010 terminou: saiu com codigo 5"));
        const size_t antes = env.ev.size();
        core.spawnd_message(exited_how_msg(B, kSpSignal, SIGSYS));
        check("exited-de-desconhecido-nao-loga", env.ev.size() == antes);
    }
    {  // EXITED
        Env env;
        env.installed[A] = env.installed[B] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.spawnd_message(exited_msg(A));
        check("exited-tira-o-app", core.state_of(A) == AppState::None && core.app_count() == 0);
        // abrir de novo: o uid continua sendo o da vez, mas o processo e novo: SET_STATE de novo
        const size_t states = env.spawn_msgs(kSpSetState, A);
        core.client_message(2, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        check("reabrir-cria-de-novo", env.spawn_msgs(kSpSpawn, A) == 2 && core.state_of(A) == AppState::Running);
        check("processo-novo-recebe-estado", env.spawn_msgs(kSpSetState, A) == states + 1);
        // morreu enquanto esperava
        Env e2;
        e2.installed[B] = true;
        AppsCore c2(e2);
        c2.client_message(5, SYS, open_msg(B));
        c2.spawnd_message(exited_msg(B));
        check("morreu-criando-responde-4", e2.open_result(5) && e2.open_result(5)->b.code == kOpenFailed && c2.app_count() == 0);
    }
    {  // spawnd cai: quem esperava recebe 4; app rodando continua
        Env env;
        env.installed[A] = env.installed[B] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.client_message(2, SYS, open_msg(B));
        core.spawnd_lost();
        check("spawnd-caiu-quem-esperava-recebe-4", env.open_result(2)->b.code == kOpenFailed && core.state_of(B) == AppState::None);
        check("spawnd-caiu-app-rodando-fica", core.state_of(A) == AppState::Running && core.fg_uid() == A);
        core.spawnd_connected();
        core.client_message(3, SYS, open_msg(B));
        check("depois-de-reconectar-funciona", env.spawn_msgs(kSpSpawn, B) == 2);
    }
    {  // tabela cheia
        Env env;
        AppsCore core(env);
        for (uint32_t i = 0; i < kCoreMaxApps; i++) env.installed[10000 + i] = true;
        env.installed[10000 + kCoreMaxApps] = true;
        for (uint32_t i = 0; i < kCoreMaxApps; i++) core.client_message(i + 1, SYS, open_msg(10000 + i));
        check("tabela-cheia-ok", core.app_count() == kCoreMaxApps);
        core.client_message(999, SYS, open_msg(10000 + kCoreMaxApps));
        check("tabela-cheia-responde-4", env.open_result(999) && env.open_result(999)->b.code == kOpenFailed && core.app_count() == kCoreMaxApps);
    }
    {  // trabalho em segundo plano
        Env env;
        env.installed[A] = env.installed[B] = true;
        env.declared[A] = 1u << kBgAudio;
        env.declared[B] = 1u << kBgAudio;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.client_message(10, A, begin_msg(kBgAudio));
        check("bg-begin-no-primeiro-plano", env.bg_code(10) == kBgOk);
        core.client_message(10, A, begin_msg(kBgTransfer));
        check("bg-tipo-nao-declarado-1", env.bg_code(10) == kBgNotDeclared);
        core.client_message(10, A, begin_msg(7));
        check("bg-tipo-desconhecido-3", env.bg_code(10) == kBgUnknownKind);
        core.client_message(2, SYS, open_msg(B));
        core.spawnd_message(spawn_ok(B));  // A vai para segundo plano, com audio ativo
        core.client_message(10, A, begin_msg(kBgAudio));
        check("bg-ja-ativo-continua-0", env.bg_code(10) == kBgOk);
        core.client_message(10, A, end_msg(kBgAudio));
        core.client_message(10, A, begin_msg(kBgAudio));
        check("bg-em-cache-sem-trabalho-2", env.bg_code(10) == kBgNotAllowed);
        const size_t drops = env.count(Ev::Drop);
        core.client_message(10, A, BgMsg{kBgOpenResult, 0, 0, 0, {}});
        check("bg-mensagem-de-tipo-errado-derruba", env.count(Ev::Drop) == drops + 1);
    }
    {  // app que o appsd nao criou (appsd reiniciado): adotado ao falar
        Env env;
        env.installed[A] = true;
        env.declared[A] = 1u << kBgAudio;
        AppsCore core(env);
        core.client_message(10, A, begin_msg(kBgAudio));
        check("adotado-roda", core.state_of(A) == AppState::Running && core.app_count() == 1);
        check("adotado-em-segundo-plano-sem-trabalho-2", env.bg_code(10) == kBgNotAllowed);
        Env e2;  // nao instalado: declared 0, tipo nao declarado
        AppsCore c2(e2);
        c2.client_message(10, B, begin_msg(kBgAudio));
        check("adotado-nao-instalado-1", e2.bg_code(10) == kBgNotDeclared);
    }
    {  // trabalho ativo some quando o app morre
        Env env;
        env.installed[A] = true;
        env.declared[A] = 1u << kBgAudio;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.client_message(10, A, begin_msg(kBgAudio));
        core.spawnd_message(exited_msg(A));
        core.client_message(1, SYS, open_msg(A));  // abre de novo: processo novo, estado limpo, na frente
        core.spawnd_message(spawn_ok(A));
        core.client_message(10, A, begin_msg(kBgAudio));
        check("estado-bg-limpo-apos-exited", env.bg_code(10) == kBgOk && core.state_of(A) == AppState::Running);
    }
    {  // janelas
        Env env;
        env.installed[A] = env.installed[B] = true;
        AppsCore core(env);
        core.window_new(1, 5);  // uid de sistema: nada
        check("janela-de-sistema-sem-comando", env.count(Ev::Fg) == 0);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.window_new(2, A);
        check("janela-nova-do-app-da-vez-foreground", env.count(Ev::Fg) == 1);
        core.window_new(3, B);
        check("janela-de-outro-app-sem-comando", env.count(Ev::Fg) == 1);
        core.window_gone(2);
        core.window_gone(999);
        for (uint32_t w = 10; w < 18; w++) core.window_new(w, B);
        core.window_new(18, B);  // a nona do uid B (com a 3): recusada
        check("janela-demais-recusada-no-log", env.logged("WINDOW_NEW recusado"));
    }
    {  // dds_lost: janelas esquecidas, primeiro plano mantido, o plano volta com o WINDOW_NEW
        Env env;
        env.installed[A] = env.installed[B] = true;
        AppsCore core(env);
        core.client_message(1, SYS, open_msg(A));
        core.spawnd_message(spawn_ok(A));
        core.window_new(2, A);
        core.window_new(3, B);
        const size_t fg0 = size_t(env.count(Ev::Fg));
        core.dds_lost();
        check("dds-perdido-mantem-o-primeiro-plano", core.fg_uid() == A && core.plan().count() == 0);
        core.client_message(1, SYS, open_msg(B));
        core.spawnd_message(spawn_ok(B));
        check("dds-perdido-troca-sem-comando", core.fg_uid() == B && env.count(Ev::Fg) == fg0);
        core.window_new(3, B);
        check("dds-de-volta-janela-do-primeiro-plano-ganha-foreground", env.count(Ev::Fg) == fg0 + 1 && core.plan().count() == 1);
    }
    {  // fuzz: toda resposta sai uma vez so; ninguem fica esperando para sempre
        uint32_t seed = 12345;
        auto rnd = [&](uint32_t n) { seed = seed * 1664525u + 1013904223u; return (seed >> 8) % n; };
        for (int round = 0; round < 300; round++) {
            Env env;
            for (uint32_t u = 10000; u < 10006; u++) { env.installed[u] = true; env.declared[u] = 3; }
            AppsCore core(env);
            std::vector<ConnId> asked;  // conexoes com OPEN aceito esperando (por conta propria)
            ConnId next = 1;
            std::vector<ConnId> gone;
            for (int step = 0; step < 60; step++) {
                const uint32_t uid = 10000 + rnd(6);
                switch (rnd(9)) {
                case 0: case 1: { const ConnId c = next++; asked.push_back(c); core.client_message(c, SYS, open_msg(uid)); break; }
                case 2: core.spawnd_message(spawn_ok(uid, rnd(3) == 0 ? kSpFailed : kSpOk)); break;
                case 3: core.spawnd_message(exited_msg(uid)); break;
                case 4: core.client_message(next++, uid, begin_msg(rnd(3))); break;
                case 5: core.client_message(next++, uid, end_msg(rnd(3))); break;
                case 6: if (!asked.empty()) { const ConnId c = asked[rnd(uint32_t(asked.size()))]; gone.push_back(c); core.client_gone(c); } break;
                case 7: core.window_new(1 + rnd(40), uid); break;
                case 8: if (rnd(10) == 0) core.spawnd_lost(); else core.window_gone(1 + rnd(40)); break;
                }
                if (core.app_count() > kCoreMaxApps) { check("fuzz-tabela-estourou", false); return 1; }
            }
            core.spawnd_lost();  // fecha os pendentes
            bool pending_left = false;
            for (uint32_t u = 10000; u < 10006; u++) pending_left = pending_left || core.state_of(u) == AppState::Starting;
            bool every_answered_once = true;
            for (ConnId c : asked) {
                size_t answers = 0;
                for (auto& e : env.ev) answers += e.k == Ev::ToClient && e.c == c && e.b.type == kBgOpenResult;
                bool left = false;
                for (ConnId g : gone) left = left || g == c;
                if (answers > 1 || (answers == 0 && !left)) every_answered_once = false;
            }
            if (pending_left || !every_answered_once) {
                check("fuzz-resposta-exatamente-uma", false);
                return 1;
            }
        }
        check("fuzz-resposta-exatamente-uma", true);
    }
    {  // LIST: so o launcher e uid de sistema; um app por resposta
        Env env;
        env.installed[A] = true;
        env.installed[B] = true;
        env.home = LAUNCHER;
        AppsCore core(env);
        core.client_message(1, LAUNCHER, list_msg(0));
        const Ev* e = env.ev.empty() ? nullptr : &env.ev.back();
        check("list-launcher-recebe-o-primeiro", e && e->k == Ev::ToClient && e->c == 1 && e->b.type == kBgListResult && e->b.uid == A && strcmp(e->b.name, "app10010") == 0);
        core.client_message(1, LAUNCHER, list_msg(A));
        e = &env.ev.back();
        check("list-depois-do-primeiro-vem-o-segundo", e->b.type == kBgListResult && e->b.uid == B);
        core.client_message(1, LAUNCHER, list_msg(B));
        e = &env.ev.back();
        check("list-no-fim-uid-0-e-nome-vazio", e->b.type == kBgListResult && e->b.uid == 0 && e->b.name[0] == 0);
        core.client_message(2, SYS, list_msg(0));
        e = &env.ev.back();
        check("list-sistema-pode", e->c == 2 && e->b.type == kBgListResult && e->b.uid == A);
        check("list-nao-derruba-quem-pode", env.count(Ev::Drop) == 0);
        const size_t before = env.ev.size();
        core.client_message(3, 10002, list_msg(0));
        check("list-app-comum-derruba-sem-responder", env.drops_of(3) == 1 && env.ev.size() == before + 1);
        core.client_message(4, 30000, list_msg(0));
        check("list-uid-fora-de-qualquer-faixa-derruba", env.drops_of(4) == 1);
        env.home = 0;
        core.client_message(5, LAUNCHER, list_msg(0));
        check("list-launcher-trocado-perde-o-direito-na-hora", env.drops_of(5) == 1);
        env.home = LAUNCHER;
        core.client_message(6, LAUNCHER, list_msg(0));
        check("list-pergunta-de-novo-a-cada-pedido", env.drops_of(6) == 0 && env.list_asks >= 4);
        core.client_message(7, LAUNCHER, list_msg(0xFFFFFFFFu));
        check("list-depois-de-enorme-e-fim", env.ev.back().b.uid == 0);
        env.bad_next = 5;  // o registro devolve uid de sistema: nao sai como app
        core.client_message(8, LAUNCHER, list_msg(0));
        check("list-uid-fora-da-faixa-do-registro-vira-fim", env.ev.back().b.uid == 0 && env.ev.back().b.name[0] == 0);
        env.bad_next = A;  // o registro nao avanca (devolve o mesmo uid que veio em after)
        core.client_message(9, LAUNCHER, list_msg(A));
        check("list-registro-que-nao-avanca-vira-fim", env.ev.back().b.uid == 0);
    }
    {  // o launcher abre sozinho
        constexpr uint32_t H = 10001;
        {   // partida: spawnd conecta, nada na frente -> cria o launcher e ele vai para a frente
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            check("auto-sem-spawnd-nao-faz-nada", (core.tick(), env.spawn_msgs(kSpSpawn, H) == 0));
            core.spawnd_connected();
            check("auto-pede-o-spawn-do-launcher", env.spawn_msgs(kSpSpawn, H) == 1 && core.state_of(H) == AppState::Starting);
            check("auto-ja-esta-nascendo-nao-pede-de-novo", (core.tick(), core.tick(), env.spawn_msgs(kSpSpawn, H) == 1));
            core.spawnd_message(spawn_ok(H));
            check("auto-launcher-vai-para-a-frente", core.fg_uid() == H && core.state_of(H) == AppState::Running && env.spawn_msgs(kSpSetState, H) == 1);
            check("auto-com-launcher-na-frente-nao-mexe-mais", (core.tick(), env.spawn_msgs(kSpSpawn, H) == 1 && core.fg_uid() == H));
            check("auto-nao-tem-conexao-esperando", env.count(Ev::ToClient) == 0 && env.count(Ev::Drop) == 0);
        }
        {   // sem launcher escolhido, ou escolhido mas nao instalado: nada
            Env env;
            AppsCore core(env);
            core.spawnd_connected();
            check("auto-sem-home-nao-cria", env.count(Ev::ToSpawnd) == 0);
            env.home = H; env.auto_home = true;  // escolhido mas nao instalado
            core.tick();
            check("auto-home-nao-instalado-nao-cria", env.count(Ev::ToSpawnd) == 0);
            env.installed[H] = true;
            core.tick();
            check("auto-passa-a-criar-quando-aparece", env.spawn_msgs(kSpSpawn, H) == 1);
        }
        {   // appsd reiniciou: o spawnd conta que A esta na frente (LIVE) antes do resultado do launcher
            Env env;
            env.installed[H] = true;
            env.installed[A] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(live_msg(A, kSpForeground));
            core.spawnd_message(spawn_ok(H, kSpRunning));
            check("auto-nao-rouba-a-frente-de-quem-ja-estava", core.fg_uid() == A && core.state_of(H) == AppState::Running);
            check("auto-o-launcher-fica-atras", env.spawn_msgs(kSpSetState, H) == 1 && [&] {
                for (auto& e : env.ev) if (e.k == Ev::ToSpawnd && e.s.type == kSpSetState && e.s.uid == H) return e.s.state == kSpBackground;
                return false;
            }());
        }
        {   // o app da frente morre: o launcher (que ja roda, atras) volta para a frente sem novo spawn
            Env env;
            env.installed[H] = true;
            env.installed[A] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(spawn_ok(H));
            core.client_message(7, H, open_msg(A));
            core.spawnd_message(spawn_ok(A));
            check("auto-pre-A-na-frente", core.fg_uid() == A);
            core.spawnd_message(exited_msg(A));
            check("auto-frente-morreu-volta-ao-launcher", core.fg_uid() == H && env.spawn_msgs(kSpSpawn, H) == 1);
            check("auto-launcher-recebe-primeiro-plano", [&] {
                size_t n = 0;
                for (auto& e : env.ev) n += e.k == Ev::ToSpawnd && e.s.type == kSpSetState && e.s.uid == H && e.s.state == kSpForeground;
                return n == 2;
            }());
        }
        {   // app em segundo plano morre: a frente nao muda
            Env env;
            env.installed[H] = true;
            env.installed[A] = true;
            env.installed[B] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(spawn_ok(H));
            core.client_message(7, H, open_msg(A));
            core.spawnd_message(spawn_ok(A));
            core.client_message(7, H, open_msg(B));
            core.spawnd_message(spawn_ok(B));
            core.spawnd_message(exited_msg(A));
            check("auto-morte-em-segundo-plano-nao-mexe-na-frente", core.fg_uid() == B);
        }
        {   // OPEN explicito pendente: o automatico espera
            Env env;
            env.installed[H] = true;
            env.installed[A] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(spawn_ok(H));
            core.client_message(7, H, open_msg(A));
            core.spawnd_message(spawn_ok(A));
            core.spawnd_message(exited_msg(A));          // volta ao launcher
            core.client_message(8, H, open_msg(A));      // abre A de novo: esta Starting
            core.tick();
            check("auto-open-pendente-nao-e-atropelado", core.fg_uid() == H && core.state_of(A) == AppState::Starting);
            core.spawnd_message(spawn_ok(A));
            check("auto-open-pendente-completa", core.fg_uid() == A);
        }
        {   // app pedido nao nasce: a frente fica com o launcher
            Env env;
            env.installed[H] = true;
            env.installed[A] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(spawn_ok(H));
            core.spawnd_message(exited_msg(H));          // launcher cai: abre de novo
            check("auto-launcher-caiu-cria-outro", env.spawn_msgs(kSpSpawn, H) == 2 && core.state_of(H) == AppState::Starting);
            core.spawnd_message(spawn_ok(H));
            core.client_message(7, H, open_msg(A));
            core.spawnd_message(spawn_ok(A, kSpFailed));
            check("auto-app-nao-nasceu-launcher-segue-na-frente", core.fg_uid() == H && core.state_of(A) == AppState::None);
        }
        {   // launcher que morre ao nascer: no maximo kHomeMaxTries por janela, depois desiste; reabre passada a janela
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            for (uint32_t i = 0; i < 20; i++) {
                core.spawnd_message(spawn_ok(H, kSpFailed));
                env.clock_ms += 100;
            }
            check("auto-laco-limitado", env.spawn_msgs(kSpSpawn, H) == kHomeMaxTries);
            check("auto-desiste-e-avisa-uma-vez", env.logged("desisto") && [&] {
                size_t n = 0;
                for (auto& e : env.ev) n += e.k == Ev::Log && e.text.find("desisto") != std::string::npos;
                return n == 1;
            }());
            check("auto-desistiu-nao-acorda-o-laco-sem-motivo", core.wants_tick());
            env.clock_ms += kHomeBurstMs;
            core.tick();
            check("auto-passada-a-janela-tenta-de-novo", env.spawn_msgs(kSpSpawn, H) == kHomeMaxTries + 1);
        }
        {   // o launcher morre depois de rodar (mesma regra de limite)
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            for (uint32_t i = 0; i < 20; i++) {
                core.spawnd_message(spawn_ok(H));
                core.spawnd_message(exited_msg(H));
                env.clock_ms += 50;
            }
            check("auto-launcher-que-cai-depois-de-rodar-tambem-e-limitado", env.spawn_msgs(kSpSpawn, H) == kHomeMaxTries && core.fg_uid() == 0);
        }
        {   // spawnd cai e volta: zera a conta e cria de novo
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(spawn_ok(H));
            core.spawnd_lost();
            check("auto-spawnd-caiu-nao-tenta", (core.tick(), env.spawn_msgs(kSpSpawn, H) == 1 && !core.wants_tick()));
            core.spawnd_connected();
            check("auto-spawnd-voltou-launcher-adotado-ou-criado", env.spawn_msgs(kSpSpawn, H) == 1 || env.spawn_msgs(kSpSpawn, H) == 2);
        }
        {   // spawnd conectado mas o envio falha: nao fica registro pendurado
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            env.spawnd_up = false;
            AppsCore core(env);
            core.spawnd_connected();
            check("auto-envio-falhou-sem-registro", core.state_of(H) == AppState::None && core.app_count() == 0 && env.count(Ev::ToSpawnd) == 0);
            env.spawnd_up = true;
            core.tick();
            check("auto-tenta-de-novo-no-tick", core.state_of(H) == AppState::Starting);
        }
        {   // launcher trocado: vale o do momento
            Env env;
            env.installed[H] = true;
            env.installed[A] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(spawn_ok(H));
            env.home = A;
            core.spawnd_message(exited_msg(H));
            check("auto-usa-o-launcher-atual", env.spawn_msgs(kSpSpawn, A) == 1);
        }
        {   // tabela de apps cheia: nao quebra
            Env env;
            env.installed[H] = true;
            for (uint32_t u = 10100; u < 10100 + kCoreMaxApps; u++) {
                env.installed[u] = true;
                AppsCore* dummy = nullptr; (void)dummy;
            }
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            for (uint32_t u = 10100; u < 10100 + kCoreMaxApps; u++) core.spawnd_message(live_msg(u, kSpBackground));
            core.spawnd_connected();
            check("auto-tabela-cheia-nao-cria-nem-quebra", core.app_count() == kCoreMaxApps && env.spawn_msgs(kSpSpawn, H) == 0);
        }
        {   // OPEN explicito pendente com ninguem na frente: o launcher nao passa na frente
            Env env;
            env.installed[A] = true;
            env.home = H; env.auto_home = true;  // launcher escolhido, ainda nao instalado
            AppsCore core(env);
            core.spawnd_connected();
            core.client_message(7, SYS, open_msg(A));
            env.installed[H] = true;
            core.tick();
            check("auto-open-explicito-pendente-sem-ninguem-na-frente-espera", env.spawn_msgs(kSpSpawn, H) == 0 && core.state_of(A) == AppState::Starting);
            core.spawnd_message(spawn_ok(A));
            check("auto-o-pedido-explicito-fica-com-a-frente", core.fg_uid() == A && env.spawn_msgs(kSpSpawn, H) == 0);
        }
        {   // uid fora da faixa de apps vindo do registro: ignorado
            Env env;
            env.installed[5] = true;
            env.home = 5; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.tick();
            check("auto-home-fora-da-faixa-ignorado", env.count(Ev::ToSpawnd) == 0 && core.app_count() == 0);
        }
        {   // o app sumiu entre home_app e app_lookup: nada pendurado
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            env.lookup_hides = H;
            AppsCore core(env);
            core.spawnd_connected();
            core.tick();
            check("auto-sumiu-do-registro-nao-cria", env.count(Ev::ToSpawnd) == 0 && core.app_count() == 0 && core.state_of(H) == AppState::None);
        }
        {   // desistiu: ticks seguintes nao enchem o log
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            for (uint32_t i = 0; i < kHomeMaxTries; i++) core.spawnd_message(spawn_ok(H, kSpFailed));
            for (int i = 0; i < 10; i++) core.tick();
            size_t n = 0;
            for (auto& e : env.ev) n += e.k == Ev::Log && e.text.find("desisto") != std::string::npos;
            check("auto-desistiu-avisa-so-uma-vez-mesmo-com-ticks", n == 1 && env.spawn_msgs(kSpSpawn, H) == kHomeMaxTries);
        }
        {   // o processo morre antes do resultado: cria outro na hora
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_message(exited_msg(H));
            check("auto-morreu-antes-do-resultado-cria-outro", env.spawn_msgs(kSpSpawn, H) == 2);
        }
        {   // spawnd cai com o launcher nascendo: nao tenta enquanto cai; volta, tenta de novo e a conta zera
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            core.spawnd_connected();
            core.spawnd_lost();
            check("auto-spawnd-caiu-limpa-o-que-nascia", core.state_of(H) == AppState::None && !core.wants_tick());
            env.ev.clear();
            core.tick();
            check("auto-spawnd-fora-do-ar-nao-cria", env.count(Ev::ToSpawnd) == 0);
            core.spawnd_connected();
            check("auto-spawnd-voltou-cria-de-novo", env.spawn_msgs(kSpSpawn, H) == 1);
            for (uint32_t i = 0; i < kHomeMaxTries; i++) core.spawnd_message(spawn_ok(H, kSpFailed));  // gasta a conta
            core.spawnd_lost();
            core.spawnd_connected();
            check("auto-spawnd-novo-zera-a-conta", env.spawn_msgs(kSpSpawn, H) == kHomeMaxTries + 1);
        }
        {   // wants_tick
            Env env;
            env.installed[H] = true;
            env.home = H; env.auto_home = true;
            AppsCore core(env);
            check("wants-tick-sem-spawnd-nao", !core.wants_tick());
            core.spawnd_connected();
            check("wants-tick-enquanto-cria-nao", !core.wants_tick());
            core.spawnd_message(spawn_ok(H));
            check("wants-tick-com-launcher-na-frente-nao", !core.wants_tick());
        }
    }
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
