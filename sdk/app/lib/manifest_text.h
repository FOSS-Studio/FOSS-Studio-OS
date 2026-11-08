// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Etapa 1 do leitor: confere os bytes e as linhas do manifesto,
// antes de olhar qualquer chave.
#pragma once
#include "manifest.h"

// true se o texto cumpre as regras de bytes e linhas de
// docs/manifesto.md; senao false, com o primeiro erro em *err.
bool check_manifest_text(const uint8_t* data, size_t size, ParseError* err);
