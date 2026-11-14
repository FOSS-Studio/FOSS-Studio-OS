// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Montagem do .app (docs/formato-app.md): uma passada, indice reservado e
// preenchido no fim com pwrite.
#pragma once
#include "scan.h"

struct BuildError {
    char msg[160];
};

// scan: resultado de scan_dir SEM problemas. secret: chave Ed25519 de 64
// bytes (semente + publica). out_fd: arquivo vazio aberto para escrita.
// level: nivel do zstd, 1 a 19. Em falha, false com err->msg; o arquivo de
// saida fica incompleto e deve ser descartado pelo chamador.
bool build_package(const char* root, const ScanResult& scan, const uint8_t secret[64],
                   int out_fd, int level, BuildError* err);
