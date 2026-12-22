// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Prende o processo do decodificador antes de ele tocar no pacote (docs/installd.md). Em ordem:
// fecha todos os descritores menos os de `keep`, no_new_privs, limites de recursos, troca para o
// uid sem privilegio (sem grupos suplementares), zera as permissoes (capabilities) e instala o
// filtro seccomp com a lista curta de chamadas que o laco de decodificacao usa. Qualquer passo
// que falhe devolve false com o motivo em err: o chamador nao pode seguir.
#pragma once
#include <linux/filter.h>
#include <stddef.h>
#include <stdint.h>

struct HardenOptions {
    uint32_t uid;    // 0 = nao troca de uid (testes sem root)
    uint32_t gid;
    bool seccomp;
    uint64_t as_limit;  // RLIMIT_AS; 0 = nao muda
    int keep[4];     // descritores que continuam abertos (alem de 0, 1 e 2)
    size_t nkeep;
};

bool harden_process(const HardenOptions& o, char* err, size_t errcap);

// Os passos soltos, para os testes provarem cada um sem se prender ao resto.
bool harden_drop_ids(uint32_t uid, uint32_t gid, char* err, size_t errcap);
bool harden_clear_caps(char* err, size_t errcap);
bool harden_seccomp(char* err, size_t errcap);
// Programa BPF (so monta; nao toca no processo). 0 se nao coube ou a arquitetura nao e suportada.
size_t harden_filter_build(struct sock_filter* out, size_t cap);
