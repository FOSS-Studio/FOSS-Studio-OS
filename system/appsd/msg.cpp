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

// O campo do nome: texto terminado em zero, sem caractere de controle, e o resto do campo zero (so
// um jeito de escrever cada nome). Vazio so com uid 0 (fim); com uid, o nome tem de existir.
bool name_ok(const char* f, uint32_t uid) {
    size_t len = 0;
    while (len < kBgNameField && f[len] != 0) {
        const uint8_t c = uint8_t(f[len]);
        if (c < 0x20 || c == 0x7f) return false;
        len++;
    }
    if (len == kBgNameField) return false;  // sem o zero final
    for (size_t i = len; i < kBgNameField; i++)
        if (f[i] != 0) return false;
    if (len > 128) return false;
    return (uid == 0) == (len == 0);
}
bool app_uid_ok(uint32_t uid) { return uid >= 10000 && uid <= 19999; }

}  // namespace

size_t bg_msg_size(uint32_t type, BgDir dir) {
    if (dir == BgDir::ToServer) {
        if (type == kBgBegin || type == kBgEnd) return kBgHeader + 4;  // tipo
        if (type == kBgOpen || type == kBgList) return kBgHeader + 4;  // uid
    } else {
        if (type == kBgResult) return kBgHeader + 8;      // tipo, codigo
        if (type == kBgOpenResult) return kBgHeader + 8;  // uid, codigo
        if (type == kBgListResult) return kBgHeader + 4 + kBgNameField;  // uid, nome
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
    case kBgList:  // LIST aceita qualquer `depois de`: o appsd so devolve o proximo
        m.uid = a;
        break;
    case kBgListResult:
        m.uid = a;
        if (a != 0 && !app_uid_ok(a)) return BgDecodeError::BadField;
        if (!name_ok(reinterpret_cast<const char*>(p + kBgHeader + 4), a)) return BgDecodeError::BadField;
        memcpy(m.name, p + kBgHeader + 4, kBgNameField);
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
    if (m.type != kBgListResult && m.name[0] != 0) return false;  // so o LIST_RESULT tem nome
    switch (m.type) {
    case kBgBegin:
    case kBgEnd:
        if (m.uid != 0 || m.code != 0) return false;  // campo que a mensagem nao tem deve ser 0
        first = m.kind;
        break;
    case kBgOpen:
    case kBgList:
        if (m.kind != 0 || m.code != 0) return false;
        first = m.uid;
        break;
    case kBgListResult:
        if (m.kind != 0 || m.code != 0) return false;
        if (m.uid != 0 && !app_uid_ok(m.uid)) return false;
        if (!name_ok(m.name, m.uid)) return false;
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
    if (m.type == kBgListResult) memcpy(out + kBgHeader + 4, m.name, kBgNameField);
    *n = total;
    return true;
}
