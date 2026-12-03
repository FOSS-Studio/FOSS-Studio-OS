// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Limites de memoria do cgroup de cada app (docs/appsd.md, "Limites do processo do
// app"). Fracoes da memoria total (MemTotal), copiadas das proporcoes do Android no
// aparelho de 8 GB (source.android.com/docs/core/perf/memory-limiter), com uma
// diferenca: o teto duro (memory.max) e o mesmo nos dois estados; so o limite mole
// (memory.high) muda. Logica pura: quem chama le o MemTotal e escreve nos arquivos
// do cgroup.
#pragma once
#include "msg.h"

// memory.max = 5/8 (62,5%) do MemTotal, sempre.
// memory.high em primeiro plano = 90% do memory.max (56,25% do MemTotal).
// memory.high em segundo plano = 90% de 3/8 do MemTotal (33,75%).
struct MemLimits {
    uint64_t max;   // bytes, memory.max
    uint64_t high;  // bytes, memory.high
};

constexpr uint64_t kMemTotalMin = 64ull << 20;  // 64 MiB [P]: abaixo disso nenhum app inicia
constexpr uint64_t kMemTotalMax = 1ull << 50;   // 1 PiB: so evita estouro de conta

// false se o MemTotal esta fora de [kMemTotalMin, kMemTotalMax] ou state e invalido;
// *out fica zerado. Sempre high <= max < total.
bool mem_limits(uint64_t mem_total, uint32_t state, MemLimits* out);
