// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Regras do trabalho em segundo plano (docs/appsd.md): quais tipos o app declarou,
// quais estao ativos, quando um BG_BEGIN e aceito e em qual classe o app esta.
// Logica pura, sem socket e sem relogio: o appsd diz se o app esta em primeiro plano.
#pragma once
#include "msg.h"

// Bits de permissao do manifesto (sdk/app/lib/manifest.h: PermBackgroundAudio e
// PermBackgroundTransfer). O teste confere que continuam iguais.
constexpr uint16_t kBgPermAudio = 1u << 7;
constexpr uint16_t kBgPermTransfer = 1u << 8;

// Um bit por BgKind (bit 0 audio, bit 1 transfer).
struct BgApp {
    uint8_t declared;  // tipos que o manifesto declara
    uint8_t active;    // tipos com trabalho ativo; sempre subconjunto de declared
};

enum class AppClass : uint8_t {
    Foreground,  // classe 1: o app em uso
    Working,     // classe 2: segundo plano com trabalho ativo
    Cached,      // classe 3: segundo plano sem trabalho
};

// Mascara de tipos declarados a partir das permissoes do manifesto.
uint8_t bg_declared_from_permissions(uint16_t permissions);

// Aplica BG_BEGIN e devolve o BgCode. Ordem das checagens: tipo desconhecido (3),
// tipo nao declarado (1), tipo ja ativo (0, sem mudar nada), app em cache sem
// trabalho ativo (2); so entao ativa o tipo e devolve 0.
uint32_t bg_begin(BgApp* app, bool foreground, uint32_t kind);

// Aplica BG_END. Tipo inativo ou desconhecido e ignorado, sem erro.
void bg_end(BgApp* app, uint32_t kind);

AppClass bg_class(const BgApp& app, bool foreground);

// Trata uma mensagem ja decodificada (BgDir::ToServer). Devolve false se o appsd
// deve derrubar a conexao do app (mensagem que o app nao pode mandar). Com true,
// *has_reply diz se *reply deve ser enviado ao app: BEGIN responde RESULT, END nao.
bool bg_handle(BgApp* app, bool foreground, const BgMsg& in, BgMsg* reply, bool* has_reply);
