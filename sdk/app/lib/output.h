// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Nome final do .app: escolher um nome livre e reservar sem sobrescrever.
#pragma once
#include <stddef.h>

// Primeiro nome livre depois de path: saida.app -> saida2.app ... saida99.app.
// false se todos de 2 a 99 estiverem ocupados ou se nao couber em cap.
bool next_free_name(const char* path, char* out, size_t cap);

enum class CommitResult { Ok, Exists, Failed };

// Renomeia tmp para final SEM sobrescrever. Usa renameat2(RENAME_NOREPLACE)
// por syscall; se o sistema nao suportar, cai para lstat + rename.
CommitResult commit_output(const char* tmp, const char* final_path);
