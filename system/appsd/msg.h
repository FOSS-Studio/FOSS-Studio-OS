// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Mensagens do canal dos apps com o appsd (docs/appsd.md, "Canal entre os apps e o
// appsd"). Mesmo desenho do DDS: cabecalho de 8 bytes (tipo e tamanho, little
// endian) e campos fixos. Sem alocacao e sem sockets. Nomes com prefixo Bg para
// nunca colidir com os do DDS.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr uint32_t kBgHeader = 8;
constexpr uint32_t kBgMaxSize = 64;

// app -> appsd: 1 e 2. appsd -> app: 101.
enum BgType : uint32_t { kBgBegin = 1, kBgEnd = 2, kBgResult = 101 };

// Tipos de trabalho em segundo plano da v1. O decodificador aceita qualquer u32
// no campo "tipo": tipo desconhecido nao e mensagem malformada, o appsd responde
// com o codigo kBgUnknownKind.
enum BgKind : uint32_t { kBgAudio = 0, kBgTransfer = 1 };
constexpr uint32_t kBgKinds = 2;

enum BgCode : uint32_t {
    kBgOk = 0,
    kBgNotDeclared = 1,  // o manifesto nao declara o tipo
    kBgNotAllowed = 2,   // app em cache e sem trabalho ativo nao pode iniciar
    kBgUnknownKind = 3,
};
constexpr uint32_t kBgCodeMax = kBgUnknownKind;

enum class BgDir : uint8_t { ToServer, ToClient };  // ToServer = app -> appsd

// Campos alem dos usados ficam 0.
struct BgMsg {
    uint32_t type;
    uint32_t kind;  // BEGIN, END e RESULT
    uint32_t code;  // so RESULT
};

enum class BgDecodeError : uint8_t { Ok, TooShort, BadLength, UnknownType, BadField, BadFds };

// n = bytes recebidos (uma mensagem SEQPACKET inteira), nfds = fds anexados (devem
// ser 0). Em erro, *out fica zerado.
BgDecodeError bg_decode(const uint8_t* p, size_t n, uint32_t nfds, BgDir dir, BgMsg* out);
// Valida e escreve. false se invalida ou se cap for pequeno. *n = bytes escritos.
bool bg_encode(const BgMsg& m, BgDir dir, uint8_t* out, size_t cap, size_t* n);
// Tamanho total da mensagem desse tipo, ou 0 se o tipo nao existe nessa direcao.
size_t bg_msg_size(uint32_t type, BgDir dir);
