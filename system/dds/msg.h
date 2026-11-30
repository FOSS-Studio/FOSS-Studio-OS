// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Mensagens do DDS (docs/protocolo-dds.md, 0.3). Uma tabela unica descreve cada
// tipo; decode, encode, testes e fuzzer saem dela. Sem alocacao, sem sockets.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr uint32_t kMsgHeader = 8;
constexpr uint32_t kMsgMaxSize = 256;
constexpr uint32_t kMsgMaxFields = 8;
constexpr uint32_t kMaxWindowsPerUid = 8;
constexpr int64_t kMaxDim = 16384;

enum class Dir : uint8_t { ToServer, ToClient };
// Canal de controle (dds-ctl, so o appsd): tabela propria, mesmo cabecalho de 8 bytes.
// No canal de controle ToServer = appsd->DDS e ToClient = DDS->appsd.
enum class Chan : uint8_t { App, Ctl };
enum class FieldKind : uint8_t { U32, I32, U64 };  // U64 guardado em int64 (ate INT64_MAX)

struct FieldSpec {
    FieldKind kind;
    int64_t min;
    int64_t max;
};

struct MsgSpec {
    uint32_t type;
    const char* name;
    Dir dir;
    uint32_t nfields;
    FieldSpec f[kMsgMaxFields];
};

enum MsgType : uint32_t {
    kMsgHello = 1, kMsgCreateWindow = 2, kMsgResize = 3, kMsgTxnBegin = 4, kMsgTxnEnd = 5,
    kMsgCommit = 6, kMsgMove = 7, kMsgSetOpacity = 8, kMsgAnimate = 9,
    kMsgRequestFrame = 10, kMsgDestroyWindow = 12,
    kMsgWelcome = 101, kMsgWindowBuffers = 102, kMsgBufferReleased = 103, kMsgFrame = 104,
    kMsgError = 106, kMsgScreenChanged = 107, kMsgTrim = 108, kMsgBuffersReclaimed = 109,
};

// Canal de controle. Os numeros repetem os do canal dos apps de proposito (tabelas
// separadas, sockets separados); uma mensagem no canal errado quase sempre cai em
// BadLength ou BadField.
enum CtlType : uint32_t {
    kCtlBackground = 1, kCtlForeground = 2, kCtlBegin = 3, kCtlEnd = 4,
    kCtlUnresponsive = 101, kCtlWindowGone = 102, kCtlSnapshotReady = 103, kCtlWindowNew = 104,
};
constexpr uint32_t kCtlTxnMax = 16;  // comandos retidos entre CTL_BEGIN e CTL_END

// Posicao de cada campo na Msg.
enum CommitField { kCommitWin, kCommitGen, kCommitBuffer, kCommitX, kCommitY, kCommitW, kCommitH, kCommitFlags };
enum AnimateField { kAnimWin, kAnimProp, kAnimX, kAnimY, kAnimMs, kAnimCurve };
enum BuffersField { kBufWin, kBufGen, kBufW, kBufH, kBufStride, kBufN };

constexpr int64_t kWinOpaque = 1, kWinSecure = 2, kCommitFence = 1;

struct Msg {
    uint32_t type;
    int64_t v[kMsgMaxFields];  // campos alem de nfields devem ser 0
};

enum class DecodeError : uint8_t { Ok, TooShort, BadLength, UnknownType, BadField, BadFds };

const MsgSpec* msg_spec(uint32_t type, Dir dir);
size_t msg_spec_count();
const MsgSpec* msg_spec_at(size_t i);
// Mesmas funcoes para um canal escolhido (as de cima sao Chan::App).
const MsgSpec* msg_spec(Chan ch, uint32_t type, Dir dir);
size_t msg_spec_count(Chan ch);
const MsgSpec* msg_spec_at(Chan ch, size_t i);
size_t msg_body_size(const MsgSpec& s);

// Faixas de cada campo e regras entre campos. Nao olha estado da sessao.
bool msg_check(const Msg& m, Dir dir);
bool msg_check(Chan ch, const Msg& m, Dir dir);

// Quantos fds (SCM_RIGHTS) a mensagem exige: COMMIT com fence = 1,
// WINDOW_BUFFERS = 3, o resto 0.
uint32_t msg_required_fds(const Msg& m);

// n = bytes recebidos (uma mensagem SEQPACKET inteira), nfds = fds anexados.
// Em erro, *out fica zerado.
DecodeError msg_decode(const uint8_t* p, size_t n, uint32_t nfds, Dir dir, Msg* out);
// No canal de controle nenhuma mensagem leva fd (nfds != 0 -> BadFds).
DecodeError msg_decode(Chan ch, const uint8_t* p, size_t n, uint32_t nfds, Dir dir, Msg* out);

// Valida e escreve. false se invalida ou se cap for pequeno. *n = bytes escritos.
bool msg_encode(const Msg& m, Dir dir, uint8_t* out, size_t cap, size_t* n);
bool msg_encode(Chan ch, const Msg& m, Dir dir, uint8_t* out, size_t cap, size_t* n);
