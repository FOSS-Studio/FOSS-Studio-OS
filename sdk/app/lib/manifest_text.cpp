// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "manifest_text.h"

#include <string.h>

namespace {

bool fail(ParseError* e, ErrorCode code, uint32_t line, const char* detail) {
    e->code = code;
    e->line = line;
    size_t n = strlen(detail);
    if (n > sizeof e->detail - 1) n = sizeof e->detail - 1;
    memcpy(e->detail, detail, n);
    e->detail[n] = 0;
    return false;
}

inline bool cont(uint8_t b) { return (b & 0xC0) == 0x80; }

// Tamanho da sequencia UTF-8 valida em p, ou 0 se invalida
// (recusa sobrelongas, substitutos e acima de U+10FFFF).
size_t utf8_len(const uint8_t* p, size_t left) {
    uint8_t b = p[0];
    if (b < 0x80) return 1;
    if (b >= 0xC2 && b <= 0xDF) {
        if (left < 2 || !cont(p[1])) return 0;
        return 2;
    }
    if (b >= 0xE0 && b <= 0xEF) {
        if (left < 3 || !cont(p[1]) || !cont(p[2])) return 0;
        if (b == 0xE0 && p[1] < 0xA0) return 0;
        if (b == 0xED && p[1] > 0x9F) return 0;
        return 3;
    }
    if (b >= 0xF0 && b <= 0xF4) {
        if (left < 4 || !cont(p[1]) || !cont(p[2]) || !cont(p[3])) return 0;
        if (b == 0xF0 && p[1] < 0x90) return 0;
        if (b == 0xF4 && p[1] > 0x8F) return 0;
        return 4;
    }
    return 0;
}

}  // namespace

bool check_manifest_text(const uint8_t* data, size_t size, ParseError* err) {
    if (size > kMaxManifestBytes) return fail(err, ErrorCode::TooLarge, 0, "mais de 16 KiB");
    if (size == 0) return fail(err, ErrorCode::BadLineEnding, 0, "manifesto vazio");

    // Passada 1: bytes.
    uint32_t line = 1;
    for (size_t i = 0; i < size;) {
        uint8_t b = data[i];
        if (b == '\n') { line++; i++; continue; }
        if (b == '\r') return fail(err, ErrorCode::BadLineEnding, line, "CR");
        if (b == '\t') return fail(err, ErrorCode::BadWhitespace, line, "tabulacao");
        if (b < 0x20 || b == 0x7F) return fail(err, ErrorCode::BadEncoding, line, "controle");
        size_t n = utf8_len(data + i, size - i);
        if (n == 0) return fail(err, ErrorCode::BadEncoding, line, "UTF-8 invalido");
        if (n == 2 && b == 0xC2 && data[i + 1] < 0xA0)
            return fail(err, ErrorCode::BadEncoding, line, "controle C1");
        i += n;
    }
    if (data[size - 1] != '\n')
        return fail(err, ErrorCode::BadLineEnding, line, "falta LF no fim");

    // Passada 2: linhas. Daqui em diante todo texto termina em '\n'.
    uint32_t ln = 0;
    bool prev_blank = false;
    for (size_t start = 0; start < size;) {
        size_t end = start;
        while (data[end] != '\n') end++;
        size_t len = end - start;
        const uint8_t* s = data + start;
        ln++;
        if (len == 0) {
            if (ln == 1) return fail(err, ErrorCode::BadWhitespace, ln, "branco no comeco");
            size_t next = end + 1;
            if (next >= size || data[next] != '[')
                return fail(err, ErrorCode::BadWhitespace, ln, "branco fora de lugar");
        } else {
            if (s[0] == ' ') return fail(err, ErrorCode::BadWhitespace, ln, "espaco no comeco");
            if (s[len - 1] == ' ') return fail(err, ErrorCode::BadWhitespace, ln, "espaco no fim");
            if (s[0] == '[' && ln > 1 && !prev_blank)
                return fail(err, ErrorCode::BadWhitespace, ln, "falta branco antes da secao");
        }
        prev_blank = (len == 0);
        start = end + 1;
    }
    return true;
}
