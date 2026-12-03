// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "limits.h"

#include <string.h>

bool mem_limits(uint64_t mem_total, uint32_t state, MemLimits* out) {
    memset(out, 0, sizeof *out);
    if (mem_total < kMemTotalMin || mem_total > kMemTotalMax) return false;
    if (state > kSpStateMax) return false;
    MemLimits l;
    l.max = mem_total * 5 / 8;
    const uint64_t base = state == kSpForeground ? l.max : mem_total * 3 / 8;
    l.high = base * 9 / 10;
    *out = l;
    return true;
}
