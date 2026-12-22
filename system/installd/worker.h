// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O trabalho de um pedido, feito num processo proprio (o "worker", filho do installd, mesmo
// uid e mesmas permissoes). Aqui moram as duas metades da separacao de privilegio:
//   - este processo (installd, pode gravar em apps/ e data/) verifica a assinatura e a tabela de chunks,
//     confere cada chunk pelo SHA-256 do indice e grava;
//   - o filho (installd-child, sem privilegio, seccomp) so descomprime (decoder.h).
#pragma once
#include "msg.h"

#include <stdint.h>

struct WorkerConfig {
    const char* root = "/";
    uint32_t decoder_uid = 0;  // uid do filho decodificador; 0 = nao troca (testes sem root)
    uint32_t decoder_gid = 0;
    bool seccomp = true;       // filtro seccomp no filho
    bool do_chown = true;      // data/<id> passa ao uid do app (precisa de CAP_CHOWN)
    uint64_t decoder_as_limit = 64ull << 20;  // RLIMIT_AS do filho
    bool test_child_abort = false;            // so para testes: o filho sai sem servir (prova que a descompressao e dele)
};

// `pkg_fd`: o .app, aberto so para leitura. O worker NAO fecha o descritor. Preenchem *res
// (type kInstResult) sempre; nunca deixam de responder.
void worker_install(const WorkerConfig& cfg, int pkg_fd, uint32_t flags, InstMsg* res);
void worker_remove(const WorkerConfig& cfg, const char* id, uint32_t flags, InstMsg* res);

// Cria data/<id> (0700) e passa ao uid do app. E o gancho prepare_data do instalador; idempotente.
bool worker_prepare_data(void* cfg, const char* root, const char* id, uint32_t uid);
