// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Regra do OPEN (docs/appsd.md, "Canal entre os apps e o appsd"): so o launcher (o
// app que atende a acao home) e os uids de sistema pedem ao appsd para abrir um
// app. Se qualquer app em primeiro plano pudesse abrir outro, dois apps poderiam
// ficar abrindo um ao outro; por isso o pedido de um app comum e recusado.
// Logica pura: o appsd diz quem pede, se o alvo esta instalado e quem esta em
// primeiro plano.
#pragma once
#include "msg.h"

constexpr uint32_t kOpenSystemUidLimit = 10000;  // uid < 10000 e de sistema (igual ao do DDS)
constexpr uint32_t kOpenAppUidFirst = 10000;
constexpr uint32_t kOpenAppUidLast = 19999;

struct OpenCaller {
    bool system;       // uid de sistema
    bool serves_home;  // app que atende a acao home (o launcher)
};

// Monta o OpenCaller a partir do uid que o SO_PEERCRED deu.
OpenCaller open_caller(uint32_t uid, bool serves_home);

struct OpenDecision {
    uint32_t code;   // OpenCode
    bool switch_fg;  // true se o primeiro plano deve mudar para o alvo
};

// Ordem das checagens: sem direito (1), uid fora da faixa de apps (2), app nao
// instalado (3). Direito vem primeiro para quem nao pode nao descobrir quais
// apps existem. Aceito (0) com o alvo ja em primeiro plano nao muda nada.
// current_fg_uid = 0 quando nao ha app em primeiro plano.
OpenDecision open_decide(const OpenCaller& caller, uint32_t target_uid, bool target_installed,
                         uint32_t current_fg_uid);

// Trata um OPEN ja decodificado (BgDir::ToServer). Devolve false se o appsd deve
// derrubar a conexao (mensagem que nao e OPEN). Com true, *reply e o OPEN_RESULT
// que sempre deve ser enviado e *switch_fg diz se o primeiro plano muda.
bool open_handle(const OpenCaller& caller, const BgMsg& in, bool target_installed,
                 uint32_t current_fg_uid, BgMsg* reply, bool* switch_fg);
