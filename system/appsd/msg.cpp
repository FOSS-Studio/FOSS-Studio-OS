// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "msg.h"

#include <string.h>

namespace {

uint32_t le32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}

}  // namespace

size_t bg_msg_size(uint32_t type, BgDir dir) {
    if (dir == BgDir::ToServer) {
        if (type == kBgBegin || type == kBgEnd) return kBgHeader + 4;  // tipo
        if (type == kBgOpen) return kBgHeader + 4;                     // uid
    } else {
        if (type == kBgResult) return kBgHeader + 8;      // tipo, codigo
        if (type == kBgOpenResult) return kBgHeader + 8;  // uid, codigo
    }
    return 0;
}

BgDecodeError bg_decode(const uint8_t* p, size_t n, uint32_t nfds, BgDir dir, BgMsg* out) {
    memset(out, 0, sizeof *out);
    if (n < kBgHeader) return BgDecodeError::TooShort;
    const uint32_t type = le32(p), size = le32(p + 4);
    if (size != n || size < kBgHeader || size > kBgMaxSize) return BgDecodeError::BadLength;
    const size_t want = bg_msg_size(type, dir);
    if (want == 0) return BgDecodeError::UnknownType;
    if (size != want) return BgDecodeError::BadLength;

    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    const uint32_t a = le32(p + kBgHeader);
    switch (type) {
    case kBgBegin:
    case kBgEnd:
        m.kind = a;
        break;
    case kBgOpen:
        m.uid = a;
        break;
    case kBgResult:
        m.kind = a;
        m.code = le32(p + kBgHeader + 4);
        if (m.code > kBgCodeMax) return BgDecodeError::BadField;
        break;
    case kBgOpenResult:
        m.uid = a;
        m.code = le32(p + kBgHeader + 4);
        if (m.code > kOpenCodeMax) return BgDecodeError::BadField;
        break;
    default:
        return BgDecodeError::UnknownType;
    }
    if (nfds != 0) return BgDecodeError::BadFds;
    *out = m;
    return BgDecodeError::Ok;
}

bool bg_encode(const BgMsg& m, BgDir dir, uint8_t* out, size_t cap, size_t* n) {
    *n = 0;
    const size_t total = bg_msg_size(m.type, dir);
    if (total == 0 || cap < total) return false;
    uint32_t first = 0;
    bool has_code = false;
    switch (m.type) {
    case kBgBegin:
    case kBgEnd:
        if (m.uid != 0 || m.code != 0) return false;  // campo que a mensagem nao tem deve ser 0
        first = m.kind;
        break;
    case kBgOpen:
        if (m.kind != 0 || m.code != 0) return false;
        first = m.uid;
        break;
    case kBgResult:
        if (m.uid != 0 || m.code > kBgCodeMax) return false;
        first = m.kind;
        has_code = true;
        break;
    case kBgOpenResult:
        if (m.kind != 0 || m.code > kOpenCodeMax) return false;
        first = m.uid;
        has_code = true;
        break;
    default:
        return false;
    }
    put32(out, m.type);
    put32(out + 4, uint32_t(total));
    put32(out + kBgHeader, first);
    if (has_code) put32(out + kBgHeader + 4, m.code);
    *n = total;
    return true;
}
