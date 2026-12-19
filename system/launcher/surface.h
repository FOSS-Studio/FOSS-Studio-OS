// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Onde se desenha: pixels BGRA pre-multiplicados (o formato dos buffers do DDS).
#pragma once
#include <stdint.h>

struct Surface {
    uint8_t* px;
    uint32_t stride, w, h;
};
