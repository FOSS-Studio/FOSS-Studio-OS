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
    } else if (type == kBgResult) {
        return kBgHeader + 8;  // tipo, codigo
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
    m.kind = le32(p + kBgHeader);
    if (type == kBgResult) {
        m.code = le32(p + kBgHeader + 4);
        if (m.code > kBgCodeMax) return BgDecodeError::BadField;
    }
    if (nfds != 0) return BgDecodeError::BadFds;
    *out = m;
    return BgDecodeError::Ok;
}

bool bg_encode(const BgMsg& m, BgDir dir, uint8_t* out, size_t cap, size_t* n) {
    *n = 0;
    const size_t total = bg_msg_size(m.type, dir);
    if (total == 0 || cap < total) return false;
    if (m.type == kBgResult) {
        if (m.code > kBgCodeMax) return false;
    } else if (m.code != 0) {
        return false;  // campo que a mensagem nao tem deve ser 0
    }
    put32(out, m.type);
    put32(out + 4, uint32_t(total));
    put32(out + kBgHeader, m.kind);
    if (m.type == kBgResult) put32(out + kBgHeader + 4, m.code);
    *n = total;
    return true;
}
