// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Varredura da pasta do app para o pack: coleta TODOS os problemas, sem
// seguir symlinks, e devolve as entradas ordenadas por bytes.
#pragma once
#include "manifest.h"
#include "package.h"

struct ScanEntry {
    char path[129];
    uint8_t type;  // kTypeFile ou kTypeDir
    uint8_t mode;  // 0 = 0644, 1 = 0755 (diretorio: sempre 1)
    uint64_t size;
};

struct ScanProblem {
    char path[160];
    char msg[128];
};

constexpr uint32_t kMaxProblemsKept = 200;

struct ScanResult {
    ScanEntry* entries;  // ordenadas por bytes; o manifest NAO esta aqui
    uint32_t entry_count;
    ScanProblem* problems;
    uint32_t problems_kept;
    uint32_t problem_total;  // pode ser maior que problems_kept
    bool too_many;           // interno
    uint8_t manifest[kMaxManifestBytes];
    size_t manifest_size;
    Manifest parsed;         // valido so se o manifest passou no parse_manifest
};

// true se NAO houve nenhum problema. Em qualquer caso chamar scan_free.
bool scan_dir(const char* root, ScanResult* r);
void scan_free(ScanResult* r);
