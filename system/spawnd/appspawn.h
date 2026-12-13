// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Regras do spawnd (docs/appsd.md, "Criacao do processo do app"), sem fork, sem
// socket e sem ler o registro: quem chama diz se o app esta instalado e a tabela
// diz o que esta rodando. O spawnd e o pai dos apps, entao sabe o que roda.
#pragma once
#include "msg.h"

constexpr uint32_t kSpAppUidFirst = 10000;
constexpr uint32_t kSpAppUidLast = 19999;
constexpr uint32_t kSpAppCount = kSpAppUidLast - kSpAppUidFirst + 1;

// Quais uids de app tem processo. Um bit por uid possivel, sem limite escolhido.
class RunTable {
public:
    RunTable();
    bool running(uint32_t uid) const;  // false para uid fora da faixa
    // Marca como rodando. false se fora da faixa ou se ja estava rodando.
    bool mark_started(uint32_t uid);
    // Marca como terminado. false se fora da faixa ou se nao estava rodando.
    bool mark_exited(uint32_t uid);
    uint32_t count() const { return n_; }
    // Ultimo estado pedido (SpState) de um app que roda; nasce em primeiro plano. Fora da faixa
    // ou sem rodar: false e nada muda.
    bool set_state(uint32_t uid, uint32_t state);
    uint32_t state_of(uint32_t uid) const;  // kSpForeground se o uid nao roda
    // Proximo uid que roda, de `from` (inclusive) para cima; 0 se nao ha mais.
    uint32_t next_running(uint32_t from) const;

private:
    uint8_t bits_[(kSpAppCount + 7) / 8];
    uint8_t bg_[(kSpAppCount + 7) / 8];  // 1 = segundo plano
    uint32_t n_;
};

// Ordem das checagens: faixa (1), instalado (2), ja rodando (4). Senao 0, e o
// spawnd cria o processo; a falha de fork ou de exec (3) so se sabe depois.
uint32_t spawn_decide(uint32_t uid, bool installed, bool running);

// Trata um SPAWN ja decodificado (SpDir::ToServer). false = derrubar a conexao
// (mensagem que nao e SPAWN). Com true, *reply e o SPAWN_RESULT; *do_spawn diz se
// o spawnd deve criar o processo (so com codigo 0).
bool spawn_handle(const SpMsg& in, bool installed, bool running, SpMsg* reply, bool* do_spawn);

// Trata um KILL. false = derrubar a conexao (nao e KILL). *do_kill = true so se o
// uid esta na faixa e rodando; KILL de app que nao roda e ignorado, sem erro e sem
// resposta (o EXITED chega quando o app morre).
bool kill_handle(const SpMsg& in, bool running, bool* do_kill);

// Trata um SET_STATE. false = derrubar a conexao (nao e SET_STATE). *do_apply = true
// so se o uid esta na faixa e rodando; para app que nao roda e ignorado, sem erro
// e sem resposta. O estado a aplicar e in.state.
bool state_handle(const SpMsg& in, bool running, bool* do_apply);

// Monta o EXITED. false se how invalido; *out fica zerado.
bool exited_msg(uint32_t uid, uint32_t how, uint32_t value, SpMsg* out);
