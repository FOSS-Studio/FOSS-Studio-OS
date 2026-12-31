// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Plano de lancamento de um app (docs/appsd.md, "Criacao do processo do app"): tudo
// que o filho do spawnd precisa fazer antes do exec, montado e validado, sem fork,
// sem socket e sem ler o registro. Quem chama le o registro e o manifesto e passa
// os valores. O spawnd revalida id e executable mesmo vindos do registro, porque e
// ele que executa o programa.
#pragma once
#include "applimits.h"

constexpr size_t kLaunchRootMax = 1024;  // <root> e base dos cgroups
constexpr size_t kLaunchIdMax = 64;      // mesma regra do manifesto
constexpr size_t kLaunchExecMax = 128;   // idem
constexpr size_t kLaunchPathMax = 1536;  // cabe o pior caso: 1024 + "/apps/" + id + "/current/" + executable
static_assert(kLaunchRootMax + 13 + kLaunchIdMax + 9 + kLaunchExecMax < kLaunchPathMax, "caminho cabe no buffer");

struct LaunchIn {
    const char* root;         // "/" ou caminho absoluto sem barra no fim
    const char* cgroup_base;  // idem, onde o init deixou a subarvore delegada
    const char* id;           // id do app (br.exemplo.app)
    uint32_t uid;             // 10000 a 19999, do registro
    const char* executable;   // do manifesto, caminho relativo
    uint64_t mem_total;       // MemTotal em bytes
    bool system = false;      // app do sistema: o codigo esta em <root>/system/apps; os dados, em <root>/data
};

struct LaunchPlan {
    char exec_path[kLaunchPathMax];  // <root>/apps/<id>/current/<executable>; argv = so este caminho
    char app_dir[kLaunchPathMax];    // <root>/apps/<id>: Landlock, leitura e execucao
    char home[kLaunchPathMax];       // <root>/data/<id>: Landlock, leitura e escrita; tambem a pasta de trabalho
    char env_home[kLaunchPathMax + 8];  // "HOME=" + home: o unico item do ambiente
    char cgroup[kLaunchPathMax];     // <cgroup_base>/app-<uid>
    uint32_t uid;
    uint32_t gid;  // igual ao uid [P]; sem grupos suplementares [P]
    AppLimits limits;  // do app em primeiro plano: o app nasce em primeiro plano
};

enum class LaunchError : uint8_t { Ok, BadRoot, BadCgroupBase, BadId, BadUid, BadExecutable, BadMemTotal };

// *out fica zerado em erro. Ordem das checagens: root, base dos cgroups, id, uid,
// executable, MemTotal.
LaunchError launch_plan(const LaunchIn& in, LaunchPlan* out);

// Regras de caminho, expostas para os testes.
bool launch_valid_base(const char* p);   // "/" ou absoluto, sem "//", ".", ".." nem barra no fim
bool launch_valid_id(const char* id);    // regra do manifesto
bool launch_valid_executable(const char* p);  // regra do manifesto
