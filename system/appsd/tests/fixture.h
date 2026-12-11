// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Raiz de teste montada com as funcoes de gravacao do proprio instalador (sdk/app/lib). Fica
// num arquivo a parte porque o AppState do instalador e o do core.h tem o mesmo nome.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Pasta temporaria nova ($TMPDIR ou /tmp) com o registro iniciado. false se nao der.
bool fx_new_root(char* out, size_t cap);
void fx_rm_rf(const char* path);
// Grava registro (instalado) e manifesto como o instalador grava. perms = linhas da secao
// [permission] (ex.: "background.audio\n"), ou "" para nenhuma.
bool fx_add_app(const char* root, const char* id, uint32_t uid, const char* perms);
// Registro com estado removido.
bool fx_add_removed(const char* root, const char* id, uint32_t uid);
// Troca o manifesto guardado por lixo.
bool fx_break_manifest(const char* root, const char* id);
