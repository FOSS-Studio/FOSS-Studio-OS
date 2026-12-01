// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "uidtab.h"

#include <fcntl.h>
#include <string.h>
#include <unistd.h>

namespace {

bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r'; }

bool valid_name(const char* s, size_t n) {
    if (n == 0 || n > kUidTabNameMax) return false;
    if (s[0] < 'a' || s[0] > 'z') return false;
    for (size_t i = 1; i < n; i++) {
        const char c = s[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool parse_uid(const char* s, size_t n, uint32_t* out) {
    if (n == 0 || n > 5) return false;
    if (n > 1 && s[0] == '0') return false;  // sem zeros a esquerda
    uint32_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + uint32_t(s[i] - '0');
    }
    if (v != 0 && (v < kUidSystemFirst || v > kUidSystemLast)) return false;
    *out = v;
    return true;
}

}  // namespace

UidTabError uid_table_parse(const char* text, size_t n, UidTable* out, size_t* bad_line) {
    out->n = 0;
    size_t line = 0;
    if (bad_line) *bad_line = 0;
    auto fail = [&](UidTabError e) {
        if (bad_line) *bad_line = line;
        out->n = 0;
        return e;
    };
    if (n > kUidTabFileMax) return fail(UidTabError::TooBig);
    size_t pos = 0;
    while (pos < n) {
        line++;
        size_t end = pos;
        while (end < n && text[end] != '\n') end++;
        // [pos, end) e a linha; corta o comentario e confere NUL.
        size_t stop = end;
        for (size_t i = pos; i < end; i++) {
            if (text[i] == '\0') return fail(UidTabError::BadLine);
            if (text[i] == '#') { stop = i; break; }
        }
        // dois campos separados por espaco ou tab
        const char* tok[3];
        size_t len[3];
        size_t nt = 0;
        size_t i = pos;
        while (i < stop) {
            while (i < stop && is_space(text[i])) i++;
            if (i >= stop) break;
            const size_t b = i;
            while (i < stop && !is_space(text[i])) i++;
            if (nt == 2) return fail(UidTabError::BadLine);  // campo a mais
            tok[nt] = text + b;
            len[nt] = i - b;
            nt++;
        }
        pos = end + 1;
        if (nt == 0) continue;  // linha vazia ou so comentario
        if (nt != 2) return fail(UidTabError::BadLine);
        if (!valid_name(tok[0], len[0])) return fail(UidTabError::BadName);
        uint32_t uid = 0;
        if (!parse_uid(tok[1], len[1], &uid)) return fail(UidTabError::BadUid);
        if (out->n >= kUidTabMaxEntries) return fail(UidTabError::TooMany);
        for (size_t k = 0; k < out->n; k++) {
            if (strlen(out->e[k].name) == len[0] && memcmp(out->e[k].name, tok[0], len[0]) == 0)
                return fail(UidTabError::DupName);
            if (out->e[k].uid == uid) return fail(UidTabError::DupUid);
        }
        UidEntry& e = out->e[out->n++];
        memset(&e, 0, sizeof e);
        memcpy(e.name, tok[0], len[0]);
        e.uid = uid;
    }
    return UidTabError::Ok;
}

UidTabError uid_table_load(const char* path, UidTable* out, size_t* bad_line) {
    out->n = 0;
    if (bad_line) *bad_line = 0;
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return UidTabError::Io;
    static char buf[kUidTabFileMax + 1];  // um byte a mais para notar arquivo grande
    size_t got = 0;
    for (;;) {
        const ssize_t r = read(fd, buf + got, sizeof buf - got);
        if (r < 0) {
            close(fd);
            return UidTabError::Io;
        }
        if (r == 0) break;
        got += size_t(r);
        if (got == sizeof buf) break;
    }
    close(fd);
    return uid_table_parse(buf, got, out, bad_line);
}

bool uid_table_get(const UidTable& t, const char* name, uint32_t* uid) {
    for (size_t i = 0; i < t.n; i++)
        if (strcmp(t.e[i].name, name) == 0) {
            *uid = t.e[i].uid;
            return true;
        }
    return false;
}

const char* uid_table_error_str(UidTabError e) {
    switch (e) {
    case UidTabError::Ok: return "ok";
    case UidTabError::Io: return "nao foi possivel ler o arquivo";
    case UidTabError::TooBig: return "arquivo grande demais";
    case UidTabError::TooMany: return "entradas demais";
    case UidTabError::BadLine: return "linha invalida (esperado: nome uid)";
    case UidTabError::BadName: return "nome invalido";
    case UidTabError::BadUid: return "uid invalido (so 0 e 1000 a 1999)";
    case UidTabError::DupName: return "nome repetido";
    case UidTabError::DupUid: return "uid repetido";
    }
    return "?";
}
