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
constexpr uint32_t kKeyboardUid = 1008;  // "teclado" em etc/uids: o unico que manda TEXT_INPUT
constexpr uint32_t kSystemUiUid = 1007;  // "systemui" em etc/uids: o unico que manda NAV_BACK
constexpr uint32_t kKeyBack = 158;       // KEY_BACK: o que o app recebe quando se toca em Voltar
// Altura reservada embaixo para a barra: os demais processos veem a tela sem ela.
constexpr uint32_t nav_height_for(uint32_t screen_h) { return screen_h / 16; }
constexpr uint32_t kTextBackspace = 8, kTextEnter = 10;  // os dois controles que TEXT aceita

enum class Dir : uint8_t { ToServer, ToClient };
// Canal de controle (dds-ctl, so o appsd): tabela propria, mesmo cabecalho de 8 bytes.
// No canal de controle ToServer = appsd->DDS e ToClient = DDS->appsd.
// Canal de entrada (dds-input, so o inputd): ToServer = inputd->DDS; nao ha ToClient.
enum class Chan : uint8_t { App, Ctl, Input };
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
    kMsgTextFocus = 13, kMsgTextInput = 14,  // teclado na tela (ADR-0003)
    kMsgNavBack = 15,                         // barra de navegacao (ADR-0004)
    kMsgWelcome = 101, kMsgWindowBuffers = 102, kMsgBufferReleased = 103, kMsgFrame = 104,
    kMsgError = 106, kMsgScreenChanged = 107, kMsgTrim = 108, kMsgBuffersReclaimed = 109,
    kMsgTouch = 110, kMsgKey = 111,
    kMsgText = 112, kMsgKeyboard = 113, kMsgTextShow = 114,
};

// Canal de controle. Os numeros repetem os do canal dos apps de proposito (tabelas
// separadas, sockets separados); uma mensagem no canal errado quase sempre cai em
// BadLength ou BadField.
enum CtlType : uint32_t {
    kCtlBackground = 1, kCtlForeground = 2, kCtlBegin = 3, kCtlEnd = 4,
    kCtlUnresponsive = 101, kCtlWindowGone = 102, kCtlSnapshotReady = 103, kCtlWindowNew = 104,
};
constexpr uint32_t kCtlTxnMax = 16;  // comandos retidos entre CTL_BEGIN e CTL_END

// Canal de entrada (inputd -> DDS). Coordenadas normalizadas: 0 a 65535 cobre a tela inteira nos
// dois eixos, o DDS converte para pixels. Tempo: CLOCK_MONOTONIC em ns.
enum InType : uint32_t { kInTouch = 1, kInKey = 2 };
constexpr uint32_t kMaxTouchIds = 10;  // identificadores de dedo 0 a 9
constexpr int64_t kNormMax = 65535;
// Fase de um toque (TOUCH e IN_TOUCH) e estado de uma tecla (KEY e IN_KEY).
enum TouchPhase : uint32_t { kTouchDown = 0, kTouchMove = 1, kTouchUp = 2, kTouchCancel = 3 };
enum KeyState : uint32_t { kKeyUp = 0, kKeyDown = 1, kKeyRepeat = 2 };
enum KeyMod : uint32_t { kModShift = 1, kModCtrl = 2, kModAlt = 4, kModMeta = 8 };
constexpr uint32_t kKeyCodeMax = 767;  // KEY_MAX do Linux

// Posicao de cada campo na Msg.
enum CommitField { kCommitWin, kCommitGen, kCommitBuffer, kCommitX, kCommitY, kCommitW, kCommitH, kCommitFlags };
enum AnimateField { kAnimWin, kAnimProp, kAnimX, kAnimY, kAnimMs, kAnimCurve };
enum BuffersField { kBufWin, kBufGen, kBufW, kBufH, kBufStride, kBufN };
enum TouchField { kTouchWin, kTouchId, kTouchPhaseF, kTouchX, kTouchY, kTouchTime };
enum KeyField { kKeyWin, kKeyCode, kKeyStateF, kKeyMods, kKeyTime };
enum InTouchField { kInTouchId, kInTouchPhase, kInTouchX, kInTouchY, kInTouchTime };
enum InKeyField { kInKeyCode, kInKeyState, kInKeyTime };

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
// Nos canais de controle e de entrada nenhuma mensagem leva fd (nfds != 0 -> BadFds).
DecodeError msg_decode(Chan ch, const uint8_t* p, size_t n, uint32_t nfds, Dir dir, Msg* out);

// Valida e escreve. false se invalida ou se cap for pequeno. *n = bytes escritos.
bool msg_encode(const Msg& m, Dir dir, uint8_t* out, size_t cap, size_t* n);
bool msg_encode(Chan ch, const Msg& m, Dir dir, uint8_t* out, size_t cap, size_t* n);
