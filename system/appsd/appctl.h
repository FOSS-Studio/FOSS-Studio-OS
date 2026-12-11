// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// appctl: ferramenta de linha de comando do appsd. Hoje so `appctl open <uid>`: pede ao
// appsd para abrir o app e espera o OPEN_RESULT. Quem pode pedir e o appsd que decide
// (uid de sistema, ou o launcher); aqui nao ha regra nenhuma.
#pragma once
#include <stdint.h>

constexpr const char* kAppctlDefaultSocket = "/dev/socket/appsd";
constexpr int kAppctlTimeoutMs = 10000;

enum AppctlExit : int {
    kAppctlOk = 0,       // OPEN_RESULT 0
    kAppctlRefused = 1,  // o appsd respondeu com codigo diferente de 0
    kAppctlUsage = 2,    // argumentos errados
    kAppctlNoLink = 3,   // nao conectou, conexao caiu, resposta invalida ou demorou
};

// Texto curto de um OpenCode (msg.h); "desconhecido" para o que nao existe.
const char* appctl_code_name(uint32_t code);

// appctl [-s socket] open <uid>. Escreve o resultado em out_fd e o erro de uso/ligacao em
// err_fd. Devolve um AppctlExit.
int appctl_run(int argc, char** argv, int out_fd, int err_fd, int timeout_ms = kAppctlTimeoutMs);
