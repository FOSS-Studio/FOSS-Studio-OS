// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O laco do installd (docs/installd.md): um socket SOCK_SEQPACKET (modo 0666; quem fala e
// identificado por SO_PEERCRED), um pedido por vez. Cada pedido aceito vira um processo worker
// (worker.h); enquanto ele roda, outros pedidos recebem "ocupado" na hora. O laco nao faz o
// trabalho: continua atendendo e recolhendo os workers.
#pragma once
#include "worker.h"

#include <signal.h>

typedef bool (*PeerUidFn)(int fd, void* ctx, uint32_t* uid);

struct DaemonConfig {
    const char* socket_path = nullptr;
    WorkerConfig worker;
    uint32_t max_system_uid = 9999;  // quem pede tem de ser uid de sistema (0 a este valor)
    int recv_timeout_ms = 2000;      // quanto esperar um cliente mandar o pedido depois de conectar
    PeerUidFn uid_fn = nullptr;      // so para testes; nullptr = SO_PEERCRED
    void* uid_ctx = nullptr;
    int log_fd = 2;
    int test_worker_sleep_ms = 0;    // so para testes: o worker espera isto antes de trabalhar (prova "ocupado")
};

// installd <root> <socket> [<uid do decodificador>]. false se faltar argumento ou vier invalido.
bool daemon_parse_args(int argc, char** argv, DaemonConfig* cfg);

// Sobe e atende ate SIGTERM/SIGINT. 0 = parada normal; 1 = nao subiu (socket recusado).
// Instala os proprios tratadores de sinal.
int daemon_run(const DaemonConfig& cfg);
