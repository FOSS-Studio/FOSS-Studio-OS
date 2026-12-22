// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// instctl: cliente de linha de comando do installd (docs/installd.md).
//   instctl [-s SOCKET] install ARQUIVO.app [--downgrade]
//   instctl [-s SOCKET] remove ID [--keep-data]
// Saidas: 0 feito; 1 o installd recusou (o texto vai no stderr); 2 uso errado; 3 sem resposta
// (installd fora do ar, conexao caiu, resposta invalida ou demorou).
#pragma once

constexpr const char* kInstctlDefaultSocket = "/dev/socket/installd";
constexpr int kInstctlOk = 0, kInstctlRefused = 1, kInstctlUsage = 2, kInstctlNoLink = 3;
constexpr int kInstctlDefaultTimeoutMs = 600000;  // instalar um pacote grande no QEMU demora

int instctl_run(int argc, char** argv, int out_fd, int err_fd, int timeout_ms);
