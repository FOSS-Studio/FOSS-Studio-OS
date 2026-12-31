// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Medida de desempenho (R-009): os mesmos lacos de pixel no celular (nativo) e dentro do emulador.
// Roda como programa comum ou como /init de um initramfs (ai desliga a maquina no fim).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/reboot.h>
#include "../../system/dds/blend.h"
#define NOI __attribute__((noinline))
#define NOVEC __attribute__((noinline, optimize("no-tree-vectorize")))
static const int W = 480, H = 1040, N = W * H;
static uint32_t *a, *b;
static uint64_t ns() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000000000ull + t.tv_nsec; }
NOI void f_memcpy() { memcpy(b, a, N * 4); }
NOI void f_opaque_vec() { for (int i = 0; i < N; i++) b[i] = a[i] | 0xFF000000u; }
NOVEC void f_opaque_int() { for (int i = 0; i < N; i++) b[i] = a[i] | 0xFF000000u; }
NOI void f_blend_vec() { for (int i = 0; i < N; i++) b[i] = px::over(a[i], b[i]); }
NOVEC void f_blend_int() { for (int i = 0; i < N; i++) b[i] = px::over(a[i], b[i]); }
NOI void f_syscall() { for (int i = 0; i < 1000; i++) syscall(SYS_getppid); }
static void run(const char* name, void (*f)()) {
    uint64_t t0 = ns(); f(); uint64_t first = ns() - t0, best = ~0ull;
    for (int i = 0; i < 15; i++) { t0 = ns(); f(); uint64_t d = ns() - t0; if (d < best) best = d; }
    printf("BENCH %-12s primeira %7.2f ms  melhor %7.2f ms\n", name, first / 1e6, best / 1e6);
    fflush(stdout);
}
int main() {
    a = (uint32_t*)malloc(N * 4); b = (uint32_t*)malloc(N * 4);
    for (int i = 0; i < N; i++) a[i] = 0x80402010u;
    memset(b, 0x33, N * 4);
    uint64_t t0 = ns();
    char* m = (char*)mmap(0, 16 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    for (int i = 0; i < (16 << 20); i += 4096) m[i] = 1;
    printf("BENCH paginas      16 MB novos %7.2f ms\n", (ns() - t0) / 1e6);
    run("memcpy", f_memcpy);
    run("copia_neon", f_opaque_vec);
    run("copia_int", f_opaque_int);
    run("mistura_neon", f_blend_vec);
    run("mistura_int", f_blend_int);
    run("syscall_1000", f_syscall);
    printf("BENCH fim\n"); fflush(stdout);
    if (getpid() == 1) { sync(); reboot(RB_POWER_OFF); }
}
