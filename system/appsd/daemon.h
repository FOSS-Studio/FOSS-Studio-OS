// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O laco do appsd (docs/appsd.md): junta o socket dos apps, o canal com o spawnd, o registro
// e o AppsCore. main.cpp so le os argumentos, instala os sinais e chama daemon_run.
// O canal com o DDS (dds-ctl) e opcional: sem dds_path os comandos de primeiro plano so vao para o log.
#pragma once
#include "appserver.h"
#include "appreg.h"
#include "ddsclient.h"
#include "spawnclient.h"

#include <signal.h>

struct DaemonConfig {
    const char* root = nullptr;           // "/" ou caminho absoluto (registro de apps)
    const char* socket_path = nullptr;    // socket dos apps (modo 0666)
    const char* spawnd_path = nullptr;    // socket do spawnd
    const char* dds_path = nullptr;       // socket de controle do DDS (dds-ctl); nullptr = sem canal
    int reconnect_ms = 1000;              // [P] de quanto em quanto tempo tenta o spawnd e o DDS de novo
    int poll_ms = -1;                     // teto da espera; -1 = so acorda por evento, sinal de parada ou hora de reconectar
    PeerUidFn uid_fn = nullptr;           // so para testes; nullptr = SO_PEERCRED
    void* uid_ctx = nullptr;
    int log_fd = 2;                       // para onde vai o log (uma linha por evento)
};

// appsd <root> <socket> <spawnd_socket> [<dds_ctl_socket>]. false se faltar argumento ou vier vazio.
bool daemon_parse_args(int argc, char** argv, DaemonConfig* cfg);

// Sobe, atende ate *stop ficar diferente de zero. 0 = parada normal; 1 = nao subiu (socket
// recusado). Sem spawnd o appsd sobe do mesmo jeito: OPEN de app parado responde kOpenFailed
// e ele reconecta sozinho quando o spawnd aparecer.
int daemon_run(const DaemonConfig& cfg, const volatile sig_atomic_t* stop);
