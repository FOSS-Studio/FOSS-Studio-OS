// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#pragma once
#include <stdio.h>
static int g_fail = 0;
static void check(const char* name, bool ok) {
    printf("%s %s\n", ok ? "ok" : "FALHOU", name);
    if (!ok) g_fail++;
}
static int done() {
    printf(g_fail ? "%d FALHOU\n" : "0 FALHOU\n", g_fail);
    if (!g_fail) printf("todos os testes passaram\n");
    return g_fail ? 1 : 0;
}
