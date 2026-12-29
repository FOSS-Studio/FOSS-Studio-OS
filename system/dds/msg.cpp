// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "msg.h"

#include <string.h>

namespace {

constexpr FieldSpec U(int64_t lo, int64_t hi) { return {FieldKind::U32, lo, hi}; }
constexpr FieldSpec I(int64_t lo, int64_t hi) { return {FieldKind::I32, lo, hi}; }
constexpr FieldSpec Q() { return {FieldKind::U64, 0, INT64_MAX}; }
constexpr int64_t kAny = 0xFFFFFFFF;
constexpr int64_t kPos = 65536;

constexpr FieldSpec W() { return {FieldKind::U32, 1, kAny}; }  // id_da_janela

const MsgSpec kSpecs[] = {
    {kMsgHello, "HELLO", Dir::ToServer, 2, {U(0, kAny), U(0, 0)}},
    {kMsgCreateWindow, "CREATE_WINDOW", Dir::ToServer, 3, {U(1, kMaxDim), U(1, kMaxDim), U(0, 3)}},
    {kMsgResize, "RESIZE", Dir::ToServer, 3, {W(), U(1, kMaxDim), U(1, kMaxDim)}},
    {kMsgTxnBegin, "TXN_BEGIN", Dir::ToServer, 0, {}},
    {kMsgTxnEnd, "TXN_END", Dir::ToServer, 0, {}},
    {kMsgCommit, "COMMIT", Dir::ToServer, 8,
     {W(), U(0, kAny), U(0, 2), I(0, kMaxDim - 1), I(0, kMaxDim - 1), U(1, kMaxDim), U(1, kMaxDim), U(0, 1)}},
    {kMsgMove, "MOVE", Dir::ToServer, 3, {W(), I(-kPos, kPos), I(-kPos, kPos)}},
    {kMsgSetOpacity, "SET_OPACITY", Dir::ToServer, 2, {W(), U(0, 255)}},
    {kMsgAnimate, "ANIMATE", Dir::ToServer, 6,
     {W(), U(1, 3), I(-kPos, kPos), I(-kPos, kPos), U(1, 60000), U(0, 1)}},
    {kMsgRequestFrame, "REQUEST_FRAME", Dir::ToServer, 1, {W()}},
    {kMsgDestroyWindow, "DESTROY_WINDOW", Dir::ToServer, 1, {W()}},
    {kMsgTextFocus, "TEXT_FOCUS", Dir::ToServer, 2, {W(), U(0, 1)}},
    {kMsgTextInput, "TEXT_INPUT", Dir::ToServer, 1, {U(8, 0x10FFFF)}},
    {kMsgNavBack, "NAV_BACK", Dir::ToServer, 0, {}},
    {kMsgWelcome, "WELCOME", Dir::ToClient, 7,
     {U(0, kAny), U(0, 0), U(1, kMaxDim), U(1, kMaxDim), U(1, 1000000), U(0, 900), U(1, 3)}},
    {kMsgWindowBuffers, "WINDOW_BUFFERS", Dir::ToClient, 6,
     {W(), U(0, kAny), U(1, kMaxDim), U(1, kMaxDim), U(64, kMaxDim * 4), U(3, 3)}},
    {kMsgBufferReleased, "BUFFER_RELEASED", Dir::ToClient, 3, {W(), U(0, kAny), U(0, 2)}},
    {kMsgFrame, "FRAME", Dir::ToClient, 3, {W(), U(0, kAny), Q()}},
    {kMsgError, "ERROR", Dir::ToClient, 1, {U(1, 9)}},
    {kMsgScreenChanged, "SCREEN_CHANGED", Dir::ToClient, 4,
     {U(1, kMaxDim), U(1, kMaxDim), U(0, 3), U(1, 1000000)}},
    {kMsgTrim, "TRIM", Dir::ToClient, 0, {}},
    {kMsgBuffersReclaimed, "BUFFERS_RECLAIMED", Dir::ToClient, 1, {W()}},
    // Entrada: x e y em pixels da janela; fora dela quando o dedo sai (o toque fica preso a janela
    // onde comecou). tempo em ns, CLOCK_MONOTONIC.
    {kMsgTouch, "TOUCH", Dir::ToClient, 6, {W(), U(0, kMaxTouchIds - 1), U(0, 3), I(-kPos, kPos), I(-kPos, kPos), Q()}},
    {kMsgKey, "KEY", Dir::ToClient, 5, {W(), U(1, kKeyCodeMax), U(0, 2), U(0, 15), Q()}},
    // Texto do teclado na tela: um codepoint por mensagem.
    {kMsgText, "TEXT", Dir::ToClient, 2, {W(), U(8, 0x10FFFF)}},
    {kMsgKeyboard, "KEYBOARD", Dir::ToClient, 2, {W(), U(0, kMaxDim)}},
    {kMsgTextShow, "TEXT_SHOW", Dir::ToClient, 1, {U(0, 1)}},
};

// Canal de controle (dds-ctl). Ver CtlType em msg.h.
constexpr int64_t kUidMax = 19999;  // igual a kAppUidMax de core.h
const MsgSpec kCtlSpecs[] = {
    {kCtlBackground, "BACKGROUND", Dir::ToServer, 1, {W()}},
    {kCtlForeground, "FOREGROUND", Dir::ToServer, 1, {W()}},
    {kCtlBegin, "CTL_BEGIN", Dir::ToServer, 0, {}},
    {kCtlEnd, "CTL_END", Dir::ToServer, 0, {}},
    {kCtlUnresponsive, "UNRESPONSIVE", Dir::ToClient, 1, {W()}},
    {kCtlWindowGone, "WINDOW_GONE", Dir::ToClient, 1, {W()}},
    {kCtlSnapshotReady, "SNAPSHOT_READY", Dir::ToClient, 1, {W()}},
    {kCtlWindowNew, "WINDOW_NEW", Dir::ToClient, 2, {W(), U(0, kUidMax)}},
};

// Canal de entrada (dds-input). Ver InType em msg.h.
const MsgSpec kInputSpecs[] = {
    {kInTouch, "IN_TOUCH", Dir::ToServer, 5, {U(0, kMaxTouchIds - 1), U(0, 3), U(0, kNormMax), U(0, kNormMax), Q()}},
    {kInKey, "IN_KEY", Dir::ToServer, 3, {U(1, kKeyCodeMax), U(0, 2), Q()}},
};

const MsgSpec* table(Chan ch, size_t* n) {
    if (ch == Chan::Input) {
        *n = sizeof kInputSpecs / sizeof kInputSpecs[0];
        return kInputSpecs;
    }
    if (ch == Chan::Ctl) {
        *n = sizeof kCtlSpecs / sizeof kCtlSpecs[0];
        return kCtlSpecs;
    }
    *n = sizeof kSpecs / sizeof kSpecs[0];
    return kSpecs;
}

uint32_t le32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

uint64_t le64(const uint8_t* p) { return uint64_t(le32(p)) | (uint64_t(le32(p + 4)) << 32); }

void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}

void put64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; i++) p[i] = uint8_t(v >> (8 * i));
}

size_t fsize(FieldKind k) { return k == FieldKind::U64 ? 8 : 4; }

}  // namespace

size_t msg_spec_count(Chan ch) {
    size_t n = 0;
    table(ch, &n);
    return n;
}
const MsgSpec* msg_spec_at(Chan ch, size_t i) {
    size_t n = 0;
    const MsgSpec* t = table(ch, &n);
    return i < n ? &t[i] : nullptr;
}
size_t msg_spec_count() { return msg_spec_count(Chan::App); }
const MsgSpec* msg_spec_at(size_t i) { return msg_spec_at(Chan::App, i); }

const MsgSpec* msg_spec(Chan ch, uint32_t type, Dir dir) {
    size_t n = 0;
    const MsgSpec* t = table(ch, &n);
    for (size_t i = 0; i < n; i++)
        if (t[i].type == type && t[i].dir == dir) return &t[i];
    return nullptr;
}
const MsgSpec* msg_spec(uint32_t type, Dir dir) { return msg_spec(Chan::App, type, dir); }

size_t msg_body_size(const MsgSpec& s) {
    size_t n = 0;
    for (uint32_t i = 0; i < s.nfields; i++) n += fsize(s.f[i].kind);
    return n;
}

// Codepoint que pode ir num campo de texto: apagar, enter ou um caractere (sem controles nem substitutos).
static bool text_ok(int64_t cp) {
    if (cp == kTextBackspace || cp == kTextEnter) return true;
    if (cp < 32 || (cp >= 127 && cp <= 159)) return false;
    return cp < 0xD800 || cp > 0xDFFF;
}

bool msg_check(Chan ch, const Msg& m, Dir dir) {
    const MsgSpec* s = msg_spec(ch, m.type, dir);
    if (!s) return false;
    for (uint32_t i = 0; i < s->nfields; i++)
        if (m.v[i] < s->f[i].min || m.v[i] > s->f[i].max) return false;
    for (uint32_t i = s->nfields; i < kMsgMaxFields; i++)
        if (m.v[i] != 0) return false;
    if (ch != Chan::App) return true;

    switch (m.type) {
    case kMsgTextInput:
        if (!text_ok(m.v[0])) return false;
        break;
    case kMsgText:
        if (!text_ok(m.v[1])) return false;
        break;
    case kMsgCommit:
        if (m.v[kCommitX] + m.v[kCommitW] > kMaxDim) return false;
        if (m.v[kCommitY] + m.v[kCommitH] > kMaxDim) return false;
        break;
    case kMsgAnimate:
        if (m.v[kAnimProp] == 2 && (m.v[kAnimX] < 0 || m.v[kAnimX] > 255 || m.v[kAnimY] != 0))
            return false;
        if (m.v[kAnimProp] == 3 && (m.v[kAnimX] < 1 || m.v[kAnimX] > 10000 || m.v[kAnimY] != 0))
            return false;
        break;
    case kMsgWindowBuffers:
        if (m.v[kBufStride] % 64 != 0 || m.v[kBufStride] < 4 * m.v[kBufW]) return false;
        break;
    default:
        break;
    }
    return true;
}
bool msg_check(const Msg& m, Dir dir) { return msg_check(Chan::App, m, dir); }

uint32_t msg_required_fds(const Msg& m) {
    if (m.type == kMsgCommit) return (m.v[kCommitFlags] & kCommitFence) ? 1 : 0;
    if (m.type == kMsgWindowBuffers) return 3;
    return 0;
}

DecodeError msg_decode(Chan ch, const uint8_t* p, size_t n, uint32_t nfds, Dir dir, Msg* out) {
    memset(out, 0, sizeof *out);
    if (n < kMsgHeader) return DecodeError::TooShort;
    const uint32_t type = le32(p), size = le32(p + 4);
    if (size != n || size < kMsgHeader || size > kMsgMaxSize) return DecodeError::BadLength;
    const MsgSpec* s = msg_spec(ch, type, dir);
    if (!s) return DecodeError::UnknownType;
    if (size != kMsgHeader + msg_body_size(*s)) return DecodeError::BadLength;

    Msg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    size_t off = kMsgHeader;
    for (uint32_t i = 0; i < s->nfields; i++) {
        switch (s->f[i].kind) {
        case FieldKind::U32: m.v[i] = int64_t(le32(p + off)); break;
        case FieldKind::I32: m.v[i] = int64_t(int32_t(le32(p + off))); break;
        case FieldKind::U64: {
            const uint64_t raw = le64(p + off);
            if (raw > uint64_t(INT64_MAX)) return DecodeError::BadField;
            m.v[i] = int64_t(raw);
            break;
        }
        }
        off += fsize(s->f[i].kind);
    }
    if (!msg_check(ch, m, dir)) return DecodeError::BadField;
    if (nfds != (ch != Chan::App ? 0u : msg_required_fds(m))) return DecodeError::BadFds;
    *out = m;
    return DecodeError::Ok;
}
DecodeError msg_decode(const uint8_t* p, size_t n, uint32_t nfds, Dir dir, Msg* out) {
    return msg_decode(Chan::App, p, n, nfds, dir, out);
}

bool msg_encode(Chan ch, const Msg& m, Dir dir, uint8_t* out, size_t cap, size_t* n) {
    *n = 0;
    if (!msg_check(ch, m, dir)) return false;
    const MsgSpec* s = msg_spec(ch, m.type, dir);
    const size_t total = kMsgHeader + msg_body_size(*s);
    if (cap < total) return false;
    put32(out, m.type);
    put32(out + 4, uint32_t(total));
    size_t off = kMsgHeader;
    for (uint32_t i = 0; i < s->nfields; i++) {
        switch (s->f[i].kind) {
        case FieldKind::U32: put32(out + off, uint32_t(m.v[i])); break;
        case FieldKind::I32: put32(out + off, uint32_t(int32_t(m.v[i]))); break;
        case FieldKind::U64: put64(out + off, uint64_t(m.v[i])); break;
        }
        off += fsize(s->f[i].kind);
    }
    *n = total;
    return true;
}
bool msg_encode(const Msg& m, Dir dir, uint8_t* out, size_t cap, size_t* n) {
    return msg_encode(Chan::App, m, dir, out, cap, n);
}
