// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O cgroup de cada app: criar a pasta com os limites, trocar de estado, matar e
// remover (docs/appsd.md, "Quem prepara o cgroup"). O init monta o cgroup v2, liga os
// controladores e entrega a pasta base ao uid do spawnd; aqui so se mexe dentro dela.
// Cada funcao devolve 0 ou um errno. So escreve nos arquivos que o kernel ja criou:
// nunca cria arquivo (sem O_CREAT); se o controlador nao esta ligado, o arquivo nao
// existe e o erro e ENOENT. O que o kernel faz de verdade com cada valor so se prova
// no QEMU [?].
#pragma once
#include "applimits.h"

// <cgroup_base>/app-<uid>: absoluto, sem "//", ".", ".." nem barra no fim, e nunca "/".
// Qualquer outro caminho: EINVAL.

// Cria a pasta (modo 0755). EEXIST se ja existe; ela nao e mexida.
int cg_mkdir(const char* dir);

// Escreve memory.max, memory.high, cpu.weight e pids.max, nessa ordem, e para no
// primeiro erro (o que ja foi escrito fica). nofile nao e do cgroup (setrlimit).
int cg_write_limits(const char* dir, const AppLimits& limits);

// cg_mkdir + cg_write_limits. Se a escrita falhar, a pasta que ele criou e removida
// (nunca fica app sem limite); se a pasta ja existia (EEXIST), nao e removida.
int cg_create(const char* dir, const AppLimits& limits);

// Troca primeiro/segundo plano: reescreve memory.high e cpu.weight (kSpForeground = 0 e
// kSpBackground = 1, de msg.h). EINVAL se o estado ou o MemTotal for ruim;
// nada e escrito nesse caso. memory.max nao muda.
int cg_set_state(const char* dir, uint64_t mem_total, uint32_t state);

// Escreve 1 em cgroup.kill: SIGKILL em todos os processos do cgroup. A morte e
// assincrona; o fim vem pelo notify_exited. ENOENT se o kernel nao tem o arquivo.
int cg_kill(const char* dir);

// rmdir. EBUSY se ainda tem processo dentro.
int cg_remove(const char* dir);
