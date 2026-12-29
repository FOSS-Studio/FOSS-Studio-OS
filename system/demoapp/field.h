// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Campo de texto de prova do teclado na tela (ADR-0003). Provisorio: o campo do kit e a etapa 3.
#pragma once
#include "../launcher/surface.h"
#include "../launcher/text.h"

#include <stddef.h>
#include <stdint.h>

struct Field {
    char text[129];
    size_t len;
    bool focused;
};

// O campo fica perto do topo: o teclado nunca o cobre.
bool field_hit(uint32_t w, uint32_t h, int32_t x, int32_t y);
// Aplica um codepoint do teclado (apagar, enter ou caractere). Enter tira o foco.
void field_type(Field* f, uint32_t cp);
void field_draw(const Surface& s, Font& font, const Field& f);
