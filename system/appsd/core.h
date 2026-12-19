// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O miolo do appsd (docs/appsd.md): quem esta rodando, quem esta em primeiro plano, o
// que fazer com OPEN, BG_BEGIN e BG_END dos clientes e com o SPAWN_RESULT e o EXITED do
// spawnd. Sem socket, sem relogio e sem alocacao: tudo que toca o mundo (mandar
// mensagem, olhar o registro, avisar o DDS) fica atras de CoreEnv, e os testes trocam.
//
// OPEN [P]: o OPEN_RESULT so sai quando o resultado e conhecido. App ja rodando: na hora.
// App parado: o appsd pede o SPAWN ao spawnd e responde quando o SPAWN_RESULT chega (0 se o
// processo existe, kOpenFailed se nao). O primeiro plano so muda quando o app esta rodando
// e se esse ainda for o ultimo app pedido ("o ultimo OPEN vence").
#pragma once
#include "bg.h"
#include "open.h"
#include "plan.h"
#include "../spawnd/msg.h"

constexpr uint32_t kCoreMaxApps = 64;  // apps ao mesmo tempo [P]
constexpr uint32_t kCoreWaiters = 8;   // OPEN esperando o mesmo app ser criado [P]
constexpr uint32_t kCoreNoConn = 0xFFFFFFFFu;
// Abertura automatica do launcher [P]: no maximo kHomeMaxTries criacoes dentro de kHomeBurstMs; passada
// a janela, tenta de novo. Sem isso, um launcher que morre ao nascer viraria um laco sem pausa.
constexpr uint32_t kHomeMaxTries = 5;
constexpr int64_t kHomeBurstMs = 10000;

typedef uint32_t ConnId;

struct AppMeta {
    uint8_t bg_declared;  // tipos de trabalho em segundo plano que o manifesto declara
};

class CoreEnv {
public:
    virtual ~CoreEnv() {}
    // Registro de apps instalados. false = nao instalado (ou registro ilegivel).
    virtual bool app_lookup(uint32_t uid, AppMeta* out) = 0;
    // Este uid de app e o launcher agora? Perguntado a cada OPEN de app (nao guardado): trocar o launcher
    // ou desinstala-lo vale no pedido seguinte.
    virtual bool is_home(uint32_t uid) = 0;
    // O proximo app instalado depois de `after` (0 = do comeco), em ordem de uid; name tem kBgNameField
    // bytes. false = acabou. Perguntado a cada LIST (nada guardado).
    // O launcher escolhido (arquivo data/system/home + [action.home] no manifesto + instalado). false =
    // nenhum. Perguntado a cada tentativa de abri-lo (nada guardado).
    virtual bool home_app(uint32_t* uid) = 0;
    // Milissegundos de um relogio que so anda para frente (CLOCK_MONOTONIC).
    virtual int64_t now_ms() = 0;
    virtual bool app_next(uint32_t after, uint32_t* uid, char* name, size_t cap) = 0;
    virtual void send_client(ConnId c, const BgMsg& m) = 0;
    virtual void drop_client(ConnId c) = 0;
    // false se nao ha spawnd conectado: nada foi enviado.
    virtual bool send_spawnd(const SpMsg& m) = 0;
    // Comandos BACKGROUND/FOREGROUND para o DDS (n pode ser 0: nao chamado).
    virtual void fg_commands(const PlanOut& p) = 0;
    virtual void log(const char* line) = 0;
};

enum class AppState : uint8_t { None, Starting, Running };

// Texto do fim de um app (EXITED): "saiu com codigo 3" ou "morto por SIGSYS (...)". `how` e
// `value` vem do spawnd (SpHow: codigo de saida ou numero do sinal). Sempre termina em '\0'.
void describe_exit(uint32_t how, uint32_t value, char* out, size_t cap);

class AppsCore {
public:
    explicit AppsCore(CoreEnv& env);

    // Mensagem ja decodificada (BgDir::ToServer) de um cliente; peer_uid vem do SO_PEERCRED.
    // Mensagem que esse cliente nao pode mandar derruba a conexao (drop_client).
    void client_message(ConnId c, uint32_t peer_uid, const BgMsg& m);
    void client_gone(ConnId c);

    void spawnd_connected();
    void spawnd_lost();  // quem esperava a criacao recebe kOpenFailed
    void spawnd_message(const SpMsg& m);  // SPAWN_RESULT, EXITED e LIVE (ToClient)

    // Do dds-ctl (WINDOW_NEW e WINDOW_GONE).
    void window_new(uint32_t win, uint32_t uid);
    void window_gone(uint32_t win);
    // O canal com o DDS caiu: as janelas conhecidas deixam de valer (o DDS reenvia o que existe
    // quando o canal volta). O app em primeiro plano continua o mesmo.
    void dds_lost();

    // Chamado pelo laco a cada rodada: se nao ha app em primeiro plano, abre o launcher (ver
    // docs/appsd.md, "O launcher abre sozinho"). Barato quando nao ha nada a fazer.
    void tick();
    // Vale acordar o laco logo (ha launcher a abrir de novo)?
    bool wants_tick() const { return spawnd_up_ && plan_.fg_uid() == 0 && want_fg_ == 0 && auto_home_ == 0; }

    uint32_t fg_uid() const { return plan_.fg_uid(); }
    AppState state_of(uint32_t uid) const;
    uint32_t app_count() const { return n_; }
    const FgPlan& plan() const { return plan_; }

private:
    struct Rec {
        uint32_t uid;
        AppState state;
        BgApp bg;
        ConnId waiters[kCoreWaiters];
        uint32_t nwait;
    };
    int find(uint32_t uid) const;
    Rec* add(uint32_t uid, AppState st, uint8_t declared);
    void remove_at(int i);
    void reply_open(ConnId c, uint32_t uid, uint32_t code);
    void handle_open(ConnId c, uint32_t peer_uid, const BgMsg& m);
    void handle_list(ConnId c, uint32_t peer_uid, const BgMsg& m);
    void handle_bg(ConnId c, uint32_t peer_uid, const BgMsg& m);
    void switch_to(uint32_t uid, bool fresh);
    void ensure_home();
    void spawn_result(const SpMsg& m);
    void exited(const SpMsg& m);
    void live(const SpMsg& m);
    void reply_waiters(Rec* r, uint32_t code);
    bool send_state(uint32_t uid, uint32_t state);

    CoreEnv& env_;
    FgPlan plan_;
    Rec rec_[kCoreMaxApps];
    uint32_t n_;
    uint32_t auto_home_;  // launcher sendo criado por abertura automatica (0 = nenhum)
    bool spawnd_up_;
    int64_t burst_start_;
    uint32_t tries_;
    bool gave_up_logged_;
    uint32_t want_fg_;  // ultimo app pedido com sucesso e ainda sem ir ao primeiro plano
};
