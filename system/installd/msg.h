// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Mensagens do canal com o installd (docs/installd.md). Mesmo desenho dos outros canais: cabecalho
// de 8 bytes (tipo e tamanho, little endian), campos fixos, sem alocacao e sem sockets.
// INSTALL leva exatamente um descritor (o .app aberto so para leitura, SCM_RIGHTS); as demais
// mensagens nao levam nenhum.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr uint32_t kInstHeader = 8;
constexpr uint32_t kInstMaxSize = 192;
constexpr uint32_t kInstIdField = 132;    // id do app: ate 128 bytes, o resto zero
constexpr uint32_t kInstTextField = 160;  // texto do resultado: terminado em zero, o resto zero

// cliente -> installd: 1 (INSTALL, flags + 1 fd) e 2 (REMOVE, flags + id). installd -> cliente: 101 (RESULT).
enum InstType : uint32_t { kInstInstall = 1, kInstRemove = 2, kInstResult = 101 };

constexpr uint32_t kInstFlagDowngrade = 1;  // INSTALL
constexpr uint32_t kInstFlagKeepData = 1;   // REMOVE
constexpr uint32_t kInstFlagsMask = 1;

enum InstCode : uint32_t {
    kInstOk = 0,
    kInstDenied = 1,      // quem pede nao e uid de sistema
    kInstBusy = 2,        // ja ha uma instalacao ou remocao em andamento
    kInstBadRequest = 3,  // descritor que nao e arquivo comum so de leitura, id invalido
    kInstFailed = 4,      // o instalador recusou: `lib` diz qual (InstallError) e `text` explica
    kInstInternal = 5,    // o installd nao conseguiu nem tentar (fork, filho, trava)
};
constexpr uint32_t kInstCodeMax = kInstInternal;

enum class InstDir : uint8_t { ToServer, ToClient };

struct InstMsg {
    uint32_t type;
    uint32_t flags;  // INSTALL e REMOVE
    char id[kInstIdField];  // REMOVE
    // RESULT
    uint32_t code;     // InstCode
    uint32_t lib;      // InstallError (so com kInstFailed numa instalacao; 0 nos outros)
    uint32_t uid;      // uid do app instalado (0 se nao ha)
    uint32_t updated;  // 1 se havia versao instalada antes
    char text[kInstTextField];
};

enum class InstDecodeError : uint8_t { Ok, TooShort, BadLength, UnknownType, BadField, BadFds };

// n = bytes de uma mensagem SEQPACKET inteira; nfds = descritores anexados. Em erro *out fica zerado.
InstDecodeError inst_decode(const uint8_t* p, size_t n, uint32_t nfds, InstDir dir, InstMsg* out);
bool inst_encode(const InstMsg& m, InstDir dir, uint8_t* out, size_t cap, size_t* n);
size_t inst_msg_size(uint32_t type, InstDir dir);  // 0 = tipo inexistente nessa direcao
// Quantos descritores o tipo exige (INSTALL = 1, os outros 0).
uint32_t inst_msg_fds(uint32_t type);
