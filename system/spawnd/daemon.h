// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O laco do spawnd (docs/appsd.md, "Criacao do processo do app"): junta o socket, o
// AppBackend e o cgroup. main.cpp so lê os argumentos, instala os sinais e chama daemon_run.
#pragma once
#include "backend.h"

#include <signal.h>

struct DaemonConfig {
    const char* root = nullptr;           // "/" ou caminho absoluto (launch.h)
    const char* cgroup_base = nullptr;    // onde o init deixou a subarvore delegada
    const char* socket_path = nullptr;    // socket do appsd
    const char* meminfo = "/proc/meminfo";
    uint32_t appsd_uid = kSpDefaultAppsdUid;
    int poll_ms = -1;            // teto da espera; -1 = so acorda por pedido, fim de app (SIGCHLD) ou sinal de parada
    int sweep_timeout_ms = 2000;  // [P] por pasta velha, ao subir
    int stop_timeout_ms = 3000;   // [P] total, para os apps morrerem na parada
    SpUidFn uid_fn = nullptr;     // so para testes; nullptr = SO_PEERCRED
    void* uid_ctx = nullptr;
};

// spawnd <root> <cgroup_base> <socket>. false se o numero de argumentos estiver errado
// ou algum vier vazio; a validade dos caminhos fica para daemon_run.
bool daemon_parse_args(int argc, char** argv, DaemonConfig* cfg);

// Sobe, atende ate *stop ficar diferente de zero e para. Devolve 0 na parada normal e 1 se
// nao conseguiu subir (MemTotal ruim, caminho fora das regras, socket recusado).
// Ao subir: mata e remove as pastas app-<uid> que sobraram (decisao do Root, 09/12); pasta
// que nao sai e registrada e a subida segue. Na parada: mata os apps, espera o fim e remove
// as pastas antes de sair. cg e ops ficam com quem chama.
int daemon_run(const DaemonConfig& cfg, CgroupDriver* cg, ChildOps* ops, const volatile sig_atomic_t* stop);
