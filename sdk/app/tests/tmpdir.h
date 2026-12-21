// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Modelo de pasta temporaria dos testes: $TMPDIR/<nome> (o Termux nao tem /tmp), ou /tmp/<nome>.
#pragma once
#include <stdio.h>
#include <stdlib.h>

static inline void tmp_template(char* out, size_t cap, const char* name) {
    const char* t = getenv("TMPDIR");
    snprintf(out, cap, "%s/%s", t && *t ? t : "/tmp", name);
}
