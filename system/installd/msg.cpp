// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "msg.h"

#include "registry.h"

#include <string.h>

namespace {

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}

// Campo de texto: terminado em zero, sem controle, resto zero. min = tamanho minimo do texto.
bool text_ok(const char* f, size_t cap, size_t max, bool allow_empty) {
    size_t len = 0;
    while (len < cap && f[len] != 0) {
        const uint8_t c = uint8_t(f[len]);
        if (c < 0x20 || c == 0x7f) return false;
        len++;
    }
    if (len == cap || len > max) return false;
    for (size_t i = len; i < cap; i++)
        if (f[i] != 0) return false;
    return allow_empty || len > 0;
}
bool id_ok(const char* f) { return text_ok(f, kInstIdField, 128, false) && reg_valid_id(f); }

}  // namespace

uint32_t inst_msg_fds(uint32_t type) { return type == kInstInstall ? 1 : 0; }

size_t inst_msg_size(uint32_t type, InstDir dir) {
    if (dir == InstDir::ToServer) {
        if (type == kInstInstall) return kInstHeader + 4;
        if (type == kInstRemove) return kInstHeader + 4 + kInstIdField;
    } else if (type == kInstResult) {
        return kInstHeader + 16 + kInstTextField;
    }
    return 0;
}

InstDecodeError inst_decode(const uint8_t* p, size_t n, uint32_t nfds, InstDir dir, InstMsg* out) {
    memset(out, 0, sizeof *out);
    if (n < kInstHeader) return InstDecodeError::TooShort;
    const uint32_t type = le32(p), size = le32(p + 4);
    if (size != n || size < kInstHeader || size > kInstMaxSize) return InstDecodeError::BadLength;
    const size_t want = inst_msg_size(type, dir);
    if (want == 0) return InstDecodeError::UnknownType;
    if (size != want) return InstDecodeError::BadLength;

    InstMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    const uint8_t* b = p + kInstHeader;
    switch (type) {
    case kInstInstall:
        m.flags = le32(b);
        if (m.flags & ~kInstFlagsMask) return InstDecodeError::BadField;
        break;
    case kInstRemove:
        m.flags = le32(b);
        if (m.flags & ~kInstFlagsMask) return InstDecodeError::BadField;
        if (!id_ok(reinterpret_cast<const char*>(b + 4))) return InstDecodeError::BadField;
        memcpy(m.id, b + 4, kInstIdField);
        break;
    case kInstResult:
        m.code = le32(b);
        m.lib = le32(b + 4);
        m.uid = le32(b + 8);
        m.updated = le32(b + 12);
        if (m.code > kInstCodeMax || m.updated > 1) return InstDecodeError::BadField;
        if (m.code != kInstFailed && m.lib != 0) return InstDecodeError::BadField;
        if (!text_ok(reinterpret_cast<const char*>(b + 16), kInstTextField, kInstTextField - 1, true)) return InstDecodeError::BadField;
        memcpy(m.text, b + 16, kInstTextField);
        break;
    default:
        return InstDecodeError::UnknownType;
    }
    if (nfds != inst_msg_fds(type)) return InstDecodeError::BadFds;
    *out = m;
    return InstDecodeError::Ok;
}

bool inst_encode(const InstMsg& m, InstDir dir, uint8_t* out, size_t cap, size_t* n) {
    *n = 0;
    const size_t total = inst_msg_size(m.type, dir);
    if (total == 0 || cap < total) return false;
    memset(out, 0, total);
    put32(out, m.type);
    put32(out + 4, uint32_t(total));
    uint8_t* b = out + kInstHeader;
    switch (m.type) {
    case kInstInstall:
        if (m.id[0] || m.code || m.lib || m.uid || m.updated || m.text[0] || (m.flags & ~kInstFlagsMask)) return false;
        put32(b, m.flags);
        break;
    case kInstRemove:
        if (m.code || m.lib || m.uid || m.updated || m.text[0] || (m.flags & ~kInstFlagsMask)) return false;
        if (!id_ok(m.id)) return false;
        put32(b, m.flags);
        memcpy(b + 4, m.id, kInstIdField);
        break;
    case kInstResult:
        if (m.flags || m.id[0]) return false;
        if (m.code > kInstCodeMax || m.updated > 1 || (m.code != kInstFailed && m.lib != 0)) return false;
        if (!text_ok(m.text, kInstTextField, kInstTextField - 1, true)) return false;
        put32(b, m.code);
        put32(b + 4, m.lib);
        put32(b + 8, m.uid);
        put32(b + 12, m.updated);
        memcpy(b + 16, m.text, kInstTextField);
        break;
    default:
        return false;
    }
    *n = total;
    return true;
}
