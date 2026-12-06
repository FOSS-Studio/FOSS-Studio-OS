// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Limites do processo de cada app (docs/appsd.md, "Limites de memoria do app" e
// "Outros limites"): memoria do cgroup, peso de CPU, numero de processos e de
// arquivos abertos. Memoria: Fracoes da memoria total (MemTotal), copiadas das proporcoes do Android no
// aparelho de 8 GB (source.android.com/docs/core/perf/memory-limiter), com uma
// diferenca: o teto duro (memory.max) e o mesmo nos dois estados; so o limite mole
// (memory.high) muda. Logica pura: quem chama le o MemTotal e escreve nos arquivos
// do cgroup e no setrlimit.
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

// Os outros limites [D, 03/12]. Os numeros sao palpites meus, sem fonte [P], menos o
// nofile, que e o do Android (init.rc: "Allow up to 32K FDs per process").
constexpr uint32_t kNofile = 32768;             // RLIMIT_NOFILE, soft = hard
constexpr uint32_t kPidsMax = 4096;             // pids.max (conta processos e threads)
constexpr uint32_t kCpuWeightForeground = 100;  // cpu.weight padrao; sem corte (sem cpu.max)
constexpr uint32_t kCpuWeightBackground = 20;   // 1/5 da fatia na disputa
constexpr uint32_t kCpuWeightMin = 1, kCpuWeightMax = 10000;  // faixa do cgroup v2

struct AppLimits {
    uint64_t mem_max;   // memory.max, bytes
    uint64_t mem_high;  // memory.high, bytes
    uint32_t cpu_weight;
    uint32_t pids_max;
    uint32_t nofile;
};

// Todos os limites de um app em um estado. false como em mem_limits; *out fica zerado.
bool app_limits(uint64_t mem_total, uint32_t state, AppLimits* out);

// false se o MemTotal esta fora de [kMemTotalMin, kMemTotalMax] ou state e invalido;
// *out fica zerado. Sempre high <= max < total.
bool mem_limits(uint64_t mem_total, uint32_t state, MemLimits* out);
