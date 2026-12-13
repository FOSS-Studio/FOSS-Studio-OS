// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Filtro seccomp do app: lista de chamadas do sistema PERMITIDAS; qualquer outra mata o processo
// com SIGSYS. Aqui so se monta o programa BPF (sem tocar no processo), para poder ser conferido
// em teste por um interpretador. Quem instala e RealChildOps::seccomp (child_real.cpp).
#pragma once

#include <linux/filter.h>
#include <stddef.h>
#include <stdint.h>

constexpr size_t kSeccompMaxInsns = 1024;  // o kernel aceita ate 4096

// Arquitetura (AUDIT_ARCH_*) para a qual o filtro vale; 0 se esta compilacao nao e uma das
// suportadas (x86_64 e aarch64).
uint32_t seccomp_native_arch();

// Escreve o programa em `out` (ate `cap` instrucoes) e devolve quantas usou; 0 se nao coube
// ou se a arquitetura nao e suportada.
size_t seccomp_build(struct sock_filter* out, size_t cap);
