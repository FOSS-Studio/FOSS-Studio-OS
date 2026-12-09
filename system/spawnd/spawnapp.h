// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Cria o processo de um app a partir do plano (launch.h): cgroup, cano de aviso, fork,
// passo a passo do filho (child.h) e espera pelo exec. Em qualquer falha desfaz o que
// fez. Ver docs/appsd.md, "Criacao do processo do app".
#pragma once
#include "child.h"

#include <sys/types.h>

// O que o spawn faz no cgroup do app. Cada operacao devolve 0 ou um errno.
class CgroupDriver {
public:
    virtual ~CgroupDriver() {}
    virtual int create(const char* dir, const AppLimits& limits) = 0;  // EEXIST: pasta velha
    virtual int kill(const char* dir) = 0;
    virtual int remove(const char* dir) = 0;  // EBUSY: ainda tem processo
    virtual int set_state(const char* dir, uint64_t mem_total, uint32_t state) = 0;  // memory.high e cpu.weight
};

class RealCgroupDriver : public CgroupDriver {  // cgroup.h
public:
    int create(const char* dir, const AppLimits& limits) override;
    int kill(const char* dir) override;
    int remove(const char* dir) override;
    int set_state(const char* dir, uint64_t mem_total, uint32_t state) override;
};

struct SpawnEnv {
    CgroupDriver* cg;
    ChildOps* ops;
    int stale_timeout_ms = 2000;  // [P] espera um cgroup esvaziar
    int exec_timeout_ms = 5000;   // [P] espera o filho chegar ao exec
};

enum class SpawnWhy : uint8_t {
    Ok,
    Args,         // env incompleto ou prazo negativo; nada foi feito
    Cgroup,       // a pasta do app nao pode ser criada
    StaleCgroup,  // pasta velha que nao deu para esvaziar, remover ou recriar
    Pipe,
    Fork,
    Child,    // um passo do filho falhou: ver step e err
    Garbled,  // aviso do filho fora do formato
    ReadError,
    Timeout,  // o filho nao chegou ao exec no prazo
};

struct SpawnOutcome {
    uint32_t code;   // kSpOk ou kSpFailed, para o SPAWN_RESULT
    pid_t pid;       // -1 se falhou. Em sucesso, quem chama recolhe o processo
    SpawnWhy why;
    ChildStep step;  // so com why == Child
    int err;         // errno, quando houver
};

// remove, insistindo enquanto der EBUSY, por ate timeout_ms. 0 tambem se a pasta ja nao existe.
int cg_remove_when_empty(CgroupDriver& cg, const char* dir, int timeout_ms);

// Pasta de cgroup que sobrou (EEXIST): mata o que houver nela, espera esvaziar por ate
// stale_timeout_ms, remove e cria de novo, uma vez so.
// Chame so para um uid que nao esta rodando, senao o app vivo e morto.
SpawnOutcome spawn_app(SpawnEnv& env, const LaunchPlan& plan);
