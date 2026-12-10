// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O que o init arruma ANTES de iniciar os servicos, lendo a tabela: o dono dos
// dispositivos (opcao dev=) e a arvore de cgroup de quem pede delegate=. So olha servico
// cujo executavel existe (o supervisor ja pula os outros). Em erro registra no log e
// segue: um servico mal preparado falha sozinho e e tentado de novo, o resto do sistema
// sobe.
#pragma once
#include "initfs.h"
#include "supervisor.h"

// Devolve quantos passos falharam. cgroot: onde o cgroup v2 esta montado.
int prepare_services(InitFs& fs, const ServiceTable& table, ServiceRunner& runner, const char* cgroot, SvLog& log);
