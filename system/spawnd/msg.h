// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Mensagens do canal do appsd com o spawnd (docs/appsd.md, "Criacao do processo do
// app"). Mesmo desenho dos outros canais: cabecalho de 8 bytes (tipo e tamanho,
// little endian) e campos fixos de 4 bytes. Sem alocacao e sem sockets. Prefixo Sp
// para nunca colidir com os nomes do DDS e do appsd.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr uint32_t kSpHeader = 8;
constexpr uint32_t kSpMaxSize = 64;

// appsd -> spawnd: SPAWN (1), KILL (2) e SET_STATE (3). spawnd -> appsd:
// SPAWN_RESULT (101), EXITED (102) e LIVE (103: um app que ja rodava quando o appsd conectou,
// com o estado atual; o spawnd manda um por app logo depois de aceitar a conexao). Os numeros repetem os de outros canais de proposito (sockets
// separados); o decodificador de cada canal so conhece os seus.
enum SpType : uint32_t { kSpSpawn = 1, kSpKill = 2, kSpSetState = 3, kSpResult = 101, kSpExited = 102, kSpLive = 103 };

// Codigos do SPAWN_RESULT. 0 so depois de o programa do app ter sido executado de
// fato; se o exec falhar, 3.
enum SpCode : uint32_t {
    kSpOk = 0,
    kSpBadUid = 1,        // fora de 10000 a 19999
    kSpNotInstalled = 2,  // uid de app sem app instalado
    kSpFailed = 3,        // fork, setuid, Landlock ou exec falhou
    kSpRunning = 4,       // o app ja esta rodando
};
constexpr uint32_t kSpCodeMax = kSpRunning;

// Como o app terminou (EXITED): value e o codigo de saida ou o numero do sinal.
enum SpHow : uint32_t { kSpExit = 0, kSpSignal = 1 };
constexpr uint32_t kSpHowMax = kSpSignal;

// Estado de um app para o SET_STATE: o spawnd reajusta o memory.high do app (limites.h).
enum SpState : uint32_t { kSpForeground = 0, kSpBackground = 1 };
constexpr uint32_t kSpStateMax = kSpBackground;

enum class SpDir : uint8_t { ToServer, ToClient };  // ToServer = appsd -> spawnd

// Campos que a mensagem nao tem ficam 0 (o codificador recusa se nao estiverem).
struct SpMsg {
    uint32_t type;
    uint32_t uid;    // todas
    uint32_t code;   // SPAWN_RESULT (SpCode)
    uint32_t how;    // EXITED (SpHow)
    uint32_t value;  // EXITED
    uint32_t state;  // SET_STATE e LIVE (SpState)
};

enum class SpDecodeError : uint8_t { Ok, TooShort, BadLength, UnknownType, BadField, BadFds };

// n = bytes recebidos (uma mensagem SEQPACKET inteira), nfds = fds anexados (devem
// ser 0). Qualquer uid e aceito no fio: a faixa e regra do appspawn.h. Em erro, *out
// fica zerado.
SpDecodeError sp_decode(const uint8_t* p, size_t n, uint32_t nfds, SpDir dir, SpMsg* out);
// Valida e escreve. false se invalida ou se cap for pequeno. *n = bytes escritos.
bool sp_encode(const SpMsg& m, SpDir dir, uint8_t* out, size_t cap, size_t* n);
// Tamanho total da mensagem desse tipo, ou 0 se o tipo nao existe nessa direcao.
size_t sp_msg_size(uint32_t type, SpDir dir);
