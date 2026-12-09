// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O SpawnBackend de verdade (server.h): liga os pedidos do appsd a lookup, spawn_app e
// cgroup. Guarda o pid de cada app que roda; quando o app termina, recolhe o filho,
// remove a pasta do cgroup e so entao entrega o fim a quem chama (que manda o EXITED).
// Ver docs/appsd.md, "Criacao do processo do app". Nao tem fio proprio: o laco do
// spawnd chama poll do servidor e next_exit, um depois do outro.
#pragma once
#include "lookup.h"
#include "server.h"
#include "spawnapp.h"

// MemTotal de um arquivo no formato de /proc/meminfo, em bytes. false se faltar a linha,
// o numero for ruim, for zero ou estourar.
bool read_mem_total(const char* meminfo_path, uint64_t* bytes);

struct AppExit {
    uint32_t uid;
    uint32_t how;    // SpHow
    uint32_t value;  // codigo de saida ou numero do sinal
};

// Pastas <cgroup_base>/app-<uid> (uid de 10000 a 19999) que sobraram de uma execucao
// anterior: escreve cgroup.kill em todas e depois remove cada uma, esperando ate
// timeout_ms por pasta. Nao mexe em nada que nao tenha esse nome. found = quantas
// achou, removed = quantas sumiram, failed = quantas ficaram. false se a base for
// invalida ("/" tambem) ou nao puder ser lida.
struct SweepResult {
    uint32_t found, removed, failed;
};
bool sweep_stale_cgroups(const char* cgroup_base, CgroupDriver& cg, int timeout_ms, SweepResult* out);

class AppBackend : public SpawnBackend {
public:
    // root e cgroup_base valem como em launch.h e sao copiados. cg e ops ficam com quem
    // chama e precisam durar mais que o backend. remove_timeout_ms [P]: quanto esperar
    // a pasta do cgroup esvaziar depois que o app terminou.
    AppBackend(const char* root, const char* cgroup_base, uint64_t mem_total, CgroupDriver* cg, ChildOps* ops,
               int remove_timeout_ms = 1000);

    bool installed(uint32_t uid) override;
    uint32_t spawn(uint32_t uid) override;
    void kill_app(uint32_t uid) override;
    void set_state(uint32_t uid, uint32_t state) override;

    // Recolhe um app que terminou, se houver: kill no cgroup (pega neto que sobrou), remove
    // a pasta (insiste por remove_timeout_ms; se nao esvaziar, a pasta fica e o proximo
    // SPAWN do uid a limpa) e devolve o fim. false se nenhum terminou. Chame ate dar false.
    bool next_exit(AppExit* out);

    // Pede a morte de todos os apps que rodam (cgroup.kill); o fim de cada um vem por next_exit.
    void kill_all();

    pid_t pid_of(uint32_t uid) const;  // -1 se o app nao roda ou o uid e de fora da faixa
    uint32_t running() const { return n_; }

private:
    bool plan_dir(uint32_t uid, char* out, size_t cap) const;

    char root_[kLaunchRootMax + 1];
    char cgroup_base_[kLaunchRootMax + 1];
    uint64_t mem_total_;
    SpawnEnv env_;
    int remove_timeout_ms_;
    pid_t pids_[kSpAppCount];
    uint32_t n_;
};
