// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Inicia um servico da tabela (services.h): fork, e no filho, nesta ordem, os passos
// abaixo; o pai espera o aviso do filho ate o exec. Cada passo que falha diz qual foi e o
// errno. Para uid 0 (servico root) os passos de identidade e de permissao nao rodam.
#pragma once
#include "services.h"

#include <sys/types.h>

enum class StartStep : uint8_t {
    None = 0,
    Setsid = 1,       // sessao propria
    Tty = 2,          // abre o terminal do servico e o torna o terminal de controle
    JoinCgroup = 3,   // com o uid do init ainda, antes de largar o uid
    Rlimit = 4,       // nofile (so quem e root sobe o limite)
    Bounding = 5,     // some do limite maximo toda permissao que o servico nao pediu
    KeepCaps = 6,
    Groups = 7,
    Gid = 8,
    Uid = 9,
    Caps = 10,        // permitted, effective e inheritable = so as pedidas
    Ambient = 11,     // as pedidas atravessam o exec
    NoNewPrivs = 12,
    Stdio = 13,       // 0 = /dev/null (ou o terminal); 1 e 2 = log (ou o terminal)
    CloseFds = 14,    // tudo de 3 em diante, menos o cano de aviso
    Exec = 15,
};

struct StartEnv {
    const char* cgroot = "/sys/fs/cgroup";  // onde esta a pasta do delegate
    int log_fd = -1;       // saida e erro dos servicos (>= 3); -1 = /dev/null
    int timeout_ms = 3000;  // [P] espera pelo exec
};

struct StartResult {
    bool ok;
    pid_t pid;        // -1 se falhou
    StartStep step;   // so se falhou no filho
    int err;          // errno; ETIMEDOUT se o filho nao chegou ao exec no prazo
};

// O cgroup do delegate tem que estar pronto (cgtree_prepare). Em falha o filho ja foi
// recolhido; nao sobra processo nem descritor.
StartResult start_service(const ServiceSpec& spec, const StartEnv& env);
