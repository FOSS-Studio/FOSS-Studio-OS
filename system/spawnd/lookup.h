// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Do uid ao app: acha o <id> nos registros do instalador, le a copia do manifesto
// e monta o plano de lancamento. Usa o mesmo codigo do instalador (sdk/app/lib:
// registry, manifest) para ler os arquivos. So le; nao muda nada no disco.
// Ver docs/appsd.md e docs/formato-app.md.
#pragma once
#include "launch.h"

constexpr size_t kLookupMaxEntries = 40000;  // registros olhados por pedido; passou disso, corrompido

struct AppInfo {
    char id[kLaunchIdMax + 1];
    char executable[kLaunchExecMax + 1];
    uint16_t permissions;  // bits de Permission do manifesto (sdk/app/lib/manifest.h); o appsd le os de segundo plano
    bool home;             // o manifesto tem [action.home]: o app pode ser o launcher (o appsd confere)
    bool system;           // veio do registro do sistema (<root>/system)
};

enum class LookupError : uint8_t {
    Ok,
    NotFound,  // nenhum app instalado com esse uid
    Corrupt,   // registro ou manifesto fora das regras, uid repetido, entradas demais
    IoError,   // nao deu para ler a pasta dos registros
    BadRoot,   // root fora das regras de launch_valid_base
};

// Procura o app instalado (estado `installed`) com esse uid em
// <root>/data/system/packages e le o executable do manifesto guardado em
// <root>/data/system/manifests/<id>. Registro `removed` nao conta. Registro
// corrompido de outro app e ignorado, salvo se nenhum app casar: ai o resultado
// e Corrupt, nao NotFound. Zera *out se nao for Ok.
// Para uid abaixo de kFirstUserUid olha antes o registro do sistema (<root>/system).
LookupError lookup_app(const char* root, uint32_t uid, AppInfo* out,
                       size_t max_entries = kLookupMaxEntries);

enum class LaunchForUid : uint8_t {
    Ok,
    BadUid,        // fora de 10000 a 19999
    NotInstalled,  // vira SPAWN_RESULT 2
    Corrupt,       // vira 3
    IoError,       // vira 3
    PlanRefused,   // root, base do cgroup ou MemTotal fora das regras: vira 3
};

// lookup_app + launch_plan. Zera *out se nao for Ok.
LaunchForUid launch_for_uid(const char* root, const char* cgroup_base, uint32_t uid,
                            uint64_t mem_total, LaunchPlan* out);

// O proximo app instalado com uid maior que `after` (0 = do comeco), em ordem de uid: *uid e o
// nome do manifesto em name (cap >= 129; NUL no fim). false = nao ha mais (ou raiz fora das regras,
// pasta ilegivel, entradas demais). Registro ou manifesto corrompido, e uid instalado em dois
// registros, sao pulados: o app nao aparece (abri-lo tambem falharia). So le.
bool lookup_next_app(const char* root, uint32_t after, uint32_t* uid, char* name, size_t cap,
                     size_t max_entries = kLookupMaxEntries);
