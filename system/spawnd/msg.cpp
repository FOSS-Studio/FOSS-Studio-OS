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

size_t sp_msg_size(uint32_t type, SpDir dir) {
    if (dir == SpDir::ToServer) {
        if (type == kSpSpawn || type == kSpKill) return kSpHeader + 4;  // uid
        if (type == kSpSetState) return kSpHeader + 8;                  // uid, estado
    } else {
        if (type == kSpResult) return kSpHeader + 8;  // uid, codigo
        if (type == kSpExited) return kSpHeader + 12;  // uid, como, valor
        if (type == kSpLive) return kSpHeader + 8;     // uid, estado
    }
    return 0;
}

SpDecodeError sp_decode(const uint8_t* p, size_t n, uint32_t nfds, SpDir dir, SpMsg* out) {
    memset(out, 0, sizeof *out);
    if (n < kSpHeader) return SpDecodeError::TooShort;
    const uint32_t type = le32(p), size = le32(p + 4);
    if (size != n || size < kSpHeader || size > kSpMaxSize) return SpDecodeError::BadLength;
    const size_t want = sp_msg_size(type, dir);
    if (want == 0) return SpDecodeError::UnknownType;
    if (size != want) return SpDecodeError::BadLength;

    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.uid = le32(p + kSpHeader);
    switch (type) {
    case kSpSpawn:
    case kSpKill:
        break;
    case kSpSetState:
    case kSpLive:
        m.state = le32(p + kSpHeader + 4);
        if (m.state > kSpStateMax) return SpDecodeError::BadField;
        break;
    case kSpResult:
        m.code = le32(p + kSpHeader + 4);
        if (m.code > kSpCodeMax) return SpDecodeError::BadField;
        break;
    case kSpExited:
        m.how = le32(p + kSpHeader + 4);
        m.value = le32(p + kSpHeader + 8);
        if (m.how > kSpHowMax) return SpDecodeError::BadField;
        break;
    default:
        return SpDecodeError::UnknownType;
    }
    if (nfds != 0) return SpDecodeError::BadFds;
    *out = m;
    return SpDecodeError::Ok;
}

bool sp_encode(const SpMsg& m, SpDir dir, uint8_t* out, size_t cap, size_t* n) {
    *n = 0;
    const size_t total = sp_msg_size(m.type, dir);
    if (total == 0 || cap < total) return false;
    switch (m.type) {
    case kSpSpawn:
    case kSpKill:
        if (m.code != 0 || m.how != 0 || m.value != 0 || m.state != 0) return false;  // campo que a mensagem nao tem deve ser 0
        break;
    case kSpSetState:
        if (m.code != 0 || m.how != 0 || m.value != 0 || m.state > kSpStateMax) return false;
        break;
    case kSpResult:
        if (m.how != 0 || m.value != 0 || m.state != 0 || m.code > kSpCodeMax) return false;
        break;
    case kSpExited:
        if (m.code != 0 || m.state != 0 || m.how > kSpHowMax) return false;
        break;
    case kSpLive:
        if (m.code != 0 || m.how != 0 || m.value != 0 || m.state > kSpStateMax) return false;
        break;
    default:
        return false;
    }
    put32(out, m.type);
    put32(out + 4, uint32_t(total));
    put32(out + kSpHeader, m.uid);
    if (m.type == kSpSetState || m.type == kSpLive) put32(out + kSpHeader + 4, m.state);
    if (m.type == kSpResult) put32(out + kSpHeader + 4, m.code);
    if (m.type == kSpExited) {
        put32(out + kSpHeader + 4, m.how);
        put32(out + kSpHeader + 8, m.value);
    }
    *n = total;
    return true;
}
