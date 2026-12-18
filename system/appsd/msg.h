// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Mensagens do canal dos apps com o appsd (docs/appsd.md, "Canal entre os apps e o
// appsd"). Mesmo desenho do DDS: cabecalho de 8 bytes (tipo e tamanho, little
// endian) e campos fixos. Sem alocacao e sem sockets. Nomes com prefixo Bg para
// nunca colidir com os do DDS.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr uint32_t kBgHeader = 8;
constexpr uint32_t kBgMaxSize = 144;
constexpr uint32_t kBgNameField = 132;  // nome do app no LIST_RESULT: ate 128 bytes e o resto zero (so o fim do nome)

// app -> appsd: 1 (BG_BEGIN), 2 (BG_END), 3 (OPEN) e 4 (LIST). appsd -> app: 101 (BG_RESULT),
// 102 (OPEN_RESULT) e 103 (LIST_RESULT). OPEN e LIST so sao aceitos do launcher e de uids de
// sistema; quem decide isso e o miolo (core.h), nao o decodificador.
// LIST [P]: pede o proximo app instalado depois de `uid` (0 = do comeco, em ordem de uid). O
// LIST_RESULT traz um app (uid e nome) ou uid 0 e nome vazio quando acabou. Uma pergunta, uma
// resposta: o appsd nao tem fila de saida, entao nao manda a lista inteira de uma vez. O launcher
// precisa disso porque o app nao enxerga data/system.
enum BgType : uint32_t { kBgBegin = 1, kBgEnd = 2, kBgOpen = 3, kBgList = 4, kBgResult = 101, kBgOpenResult = 102, kBgListResult = 103 };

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

// Codigos do OPEN_RESULT. O decodificador aceita qualquer u32 no campo uid: uid
// fora da faixa nao e mensagem malformada, o appsd responde kOpenBadUid.
enum OpenCode : uint32_t {
    kOpenOk = 0,
    kOpenDenied = 1,        // quem pede nao e o launcher nem uid de sistema
    kOpenBadUid = 2,        // fora de 10000 a 19999
    kOpenNotInstalled = 3,  // uid de app sem app instalado
    kOpenFailed = 4,        // aceito, mas o processo do app nao foi criado [P]
};
constexpr uint32_t kOpenCodeMax = kOpenFailed;

enum class BgDir : uint8_t { ToServer, ToClient };  // ToServer = app -> appsd

// Campos que a mensagem nao tem ficam 0 (o codificador recusa se nao estiverem).
struct BgMsg {
    uint32_t type;
    uint32_t kind;  // BG_BEGIN, BG_END e BG_RESULT
    uint32_t uid;   // OPEN e OPEN_RESULT: uid do app de destino
    uint32_t code;  // BG_RESULT (BgCode) e OPEN_RESULT (OpenCode)
    // LIST: uid = depois de quem. LIST_RESULT: uid = o app (0 = fim) e name = o nome, ou vazio.
    char name[kBgNameField];
};

enum class BgDecodeError : uint8_t { Ok, TooShort, BadLength, UnknownType, BadField, BadFds };

// n = bytes recebidos (uma mensagem SEQPACKET inteira), nfds = fds anexados (devem
// ser 0). Em erro, *out fica zerado.
BgDecodeError bg_decode(const uint8_t* p, size_t n, uint32_t nfds, BgDir dir, BgMsg* out);
// Valida e escreve. false se invalida ou se cap for pequeno. *n = bytes escritos.
bool bg_encode(const BgMsg& m, BgDir dir, uint8_t* out, size_t cap, size_t* n);
// Tamanho total da mensagem desse tipo, ou 0 se o tipo nao existe nessa direcao.
size_t bg_msg_size(uint32_t type, BgDir dir);
