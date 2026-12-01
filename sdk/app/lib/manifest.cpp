// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Etapa 2 do leitor: chaves do topo, na ordem fixa (docs/manifesto.md).
#include "manifest.h"
#include "manifest_text.h"

#include <string.h>

namespace {

struct Span {
    const uint8_t* p;
    size_t n;
};

constexpr int KFormat = 0, KId = 1, KName = 2, KVersion = 3, KArch = 4, KType = 5,
              KApiMin = 6, KApiTarget = 7, KCategory = 8, KExecutable = 9,
              KIcon = 10, KLicense = 11, KCount = 12;

const char* const kKeyNames[KCount] = {
    "format", "id", "name", "version", "architecture", "type",
    "api_min", "api_target", "category", "executable", "icon", "license"};

const char* const kCategories[] = {"games", "tools", "media",
                                   "communication", "productivity", "other"};

// Mesma ordem do enum License em manifest.h.
const char* const kLicenses[] = {
    "0BSD", "AGPL-3.0-only", "AGPL-3.0-or-later", "Apache-2.0",
    "BSD-2-Clause", "BSD-3-Clause", "CC0-1.0", "GPL-2.0-only",
    "GPL-2.0-or-later", "GPL-3.0-only", "GPL-3.0-or-later", "ISC",
    "LGPL-2.1-only", "LGPL-2.1-or-later", "LGPL-3.0-only",
    "LGPL-3.0-or-later", "MIT", "MPL-2.0", "Unlicense", "proprietary"};

bool failn(ParseError* e, ErrorCode code, uint32_t line, const uint8_t* d, size_t dn) {
    e->code = code;
    e->line = line;
    if (dn > sizeof e->detail - 1) dn = sizeof e->detail - 1;
    memcpy(e->detail, d, dn);
    e->detail[dn] = 0;
    return false;
}

bool fail(ParseError* e, ErrorCode code, uint32_t line, const char* d) {
    return failn(e, code, line, (const uint8_t*)d, strlen(d));
}

bool fail_order(ParseError* e, uint32_t line, const char* expected, Span got) {
    char buf[64];
    size_t n = 0;
    auto add = [&](const uint8_t* s, size_t len) {
        for (size_t i = 0; i < len && n < sizeof buf - 1; i++) buf[n++] = char(s[i]);
    };
    add((const uint8_t*)"esperado ", 9);
    add((const uint8_t*)expected, strlen(expected));
    add((const uint8_t*)", veio ", 7);
    add(got.p, got.n);
    return failn(e, ErrorCode::KeyOutOfOrder, line, (const uint8_t*)buf, n);
}

bool eq(Span s, const char* lit) {
    size_t n = strlen(lit);
    return s.n == n && memcmp(s.p, lit, n) == 0;
}

int find(const char* const* tab, int count, Span s) {
    for (int i = 0; i < count; i++)
        if (eq(s, tab[i])) return i;
    return -1;
}

// So digitos, sem zero a esquerda, ate 10 digitos, valor <= max.
bool parse_uint(Span s, uint64_t max, uint32_t* out) {
    if (s.n == 0 || s.n > 10) return false;
    if (s.p[0] == '0' && s.n > 1) return false;
    uint64_t v = 0;
    for (size_t i = 0; i < s.n; i++) {
        if (s.p[i] < '0' || s.p[i] > '9') return false;
        v = v * 10 + (s.p[i] - '0');
    }
    if (v > max) return false;
    *out = uint32_t(v);
    return true;
}

// 0 = ok, 1 = sem aspas, 2 = aspas ou barra invertida dentro.
int unquote(Span v, Span* inner) {
    if (v.n < 2 || v.p[0] != '"' || v.p[v.n - 1] != '"') return 1;
    inner->p = v.p + 1;
    inner->n = v.n - 2;
    for (size_t i = 0; i < inner->n; i++)
        if (inner->p[i] == '"' || inner->p[i] == '\\') return 2;
    return 0;
}

bool need_string(Span v, Span* in, ErrorCode code, uint32_t ln, ParseError* e) {
    int q = unquote(v, in);
    if (q == 0) return true;
    return fail(e, code, ln, q == 1 ? "esperado texto entre aspas" : "aspas ou barra no texto");
}

void copy(char* dst, Span s) {
    memcpy(dst, s.p, s.n);
    dst[s.n] = 0;
}

bool valid_id(Span s) {
    if (s.n < 3 || s.n > kMaxId) return false;
    bool start = true;
    size_t parts = 1;
    for (size_t i = 0; i < s.n; i++) {
        uint8_t c = s.p[i];
        if (start) {
            if (c < 'a' || c > 'z') return false;
            start = false;
        } else if (c == '.') {
            start = true;
            parts++;
        } else if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
            return false;
        }
    }
    return !start && parts >= 2;
}

bool valid_path(Span s) {
    if (s.n == 0) return false;
    size_t comp = 0;
    for (size_t i = 0; i <= s.n; i++) {
        if (i == s.n || s.p[i] == '/') {
            size_t len = i - comp;
            if (len == 0) return false;  // comeca com /, tem //, ou termina em /
            if (len == 1 && s.p[comp] == '.') return false;
            if (len == 2 && s.p[comp] == '.' && s.p[comp + 1] == '.') return false;
            comp = i + 1;
        } else {
            uint8_t c = s.p[i];
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                  c == '-' || c == '_'))
                return false;
        }
    }
    return true;
}

bool parse_version(Span s, uint32_t v[3]) {
    if (s.n > 23) return false;
    size_t start = 0;
    int part = 0;
    for (size_t i = 0; i <= s.n; i++) {
        if (i == s.n || s.p[i] == '.') {
            if (part > 2) return false;
            Span q{s.p + start, i - start};
            if (q.n == 0 || q.n > 7) return false;
            if (!parse_uint(q, kMaxVersionPart, &v[part])) return false;
            part++;
            start = i + 1;
        }
    }
    return part == 3;
}


// Regras do name (docs/manifesto.md); usada pela chave e por [name].
bool check_name(Span v, char* dst, uint32_t ln, ParseError* e) {
    Span in{nullptr, 0};
    if (!need_string(v, &in, ErrorCode::BadName, ln, e)) return false;
    if (in.n == 0) return fail(e, ErrorCode::BadName, ln, "vazio");
    size_t chars = 0;
    for (size_t i = 0; i < in.n; i++)
        if ((in.p[i] & 0xC0) != 0x80) chars++;
    if (chars > 32) return fail(e, ErrorCode::ValueTooLong, ln, "mais de 32 caracteres");
    if (in.p[0] == ' ' || in.p[in.n - 1] == ' ')
        return fail(e, ErrorCode::BadName, ln, "espaco nas pontas");
    for (size_t i = 1; i < in.n; i++)
        if (in.p[i] == ' ' && in.p[i - 1] == ' ')
            return fail(e, ErrorCode::BadName, ln, "espaco duplo");
    copy(dst, in);
    return true;
}

const char* const kPerms[11] = {
    "network", "files.images", "files.videos", "files.audio",
    "files.documents", "files.downloads", "notifications", "background.audio",
    "background.transfer", "files.all", "install"};

int cmp_span(Span a, Span b) {
    size_t n = a.n < b.n ? a.n : b.n;
    int c = memcmp(a.p, b.p, n);
    if (c != 0) return c;
    return a.n < b.n ? -1 : (a.n > b.n ? 1 : 0);
}

bool mime_char(uint8_t c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
           c == '+' || c == '-' || c == '_';
}

// grupo/tipo em minusculas, ou grupo/* ; sem parametros, sem */*.
bool valid_mime(Span s, bool* wild) {
    size_t slash = s.n;
    for (size_t i = 0; i < s.n; i++)
        if (s.p[i] == '/') {
            slash = i;
            break;
        }
    if (slash == 0 || slash >= s.n - 1) return false;
    for (size_t i = 0; i < slash; i++)
        if (!mime_char(s.p[i])) return false;
    *wild = (s.n - slash - 1 == 1 && s.p[slash + 1] == '*');
    if (*wild) return true;
    for (size_t i = slash + 1; i < s.n; i++)
        if (!mime_char(s.p[i])) return false;
    return true;
}

// v = valor depois de "types = ": ["a/b", "c/d"]
bool parse_types(Span v, Action* a, uint32_t ln, ParseError* e) {
    if (v.n < 2 || v.p[0] != '[' || v.p[v.n - 1] != ']')
        return fail(e, ErrorCode::BadSyntax, ln, "esperado lista [...]");
    Span in{v.p + 1, v.n - 2};
    if (in.n == 0) return fail(e, ErrorCode::BadMime, ln, "lista vazia");
    size_t i = 0;
    uint8_t count = 0;
    Span prev{nullptr, 0};
    bool prev_wild = false;
    while (true) {
        if (in.p[i] != '"') return fail(e, ErrorCode::BadSyntax, ln, "esperado aspas");
        size_t st = i + 1, j = st;
        while (j < in.n && in.p[j] != '"') j++;
        if (j >= in.n) return fail(e, ErrorCode::BadSyntax, ln, "aspas sem fim");
        Span item{in.p + st, j - st};
        if (count >= kMaxTypes) return fail(e, ErrorCode::TooManyItems, ln, "mais de 32 tipos");
        if (item.n > kMaxMime) return fail(e, ErrorCode::ValueTooLong, ln, "tipo > 64 bytes");
        bool wild = false;
        if (!valid_mime(item, &wild)) return failn(e, ErrorCode::BadMime, ln, item.p, item.n);
        if (count > 0) {
            if (cmp_span(prev, item) >= 0)
                return failn(e, ErrorCode::MimeNotSorted, ln, item.p, item.n);
            if (prev_wild && item.n >= prev.n && memcmp(item.p, prev.p, prev.n - 1) == 0)
                return failn(e, ErrorCode::MimeRedundant, ln, item.p, item.n);
        }
        copy(a->types[count], item);
        count++;
        prev = item;
        prev_wild = wild;
        i = j + 1;
        if (i == in.n) break;
        if (i + 2 >= in.n || in.p[i] != ',' || in.p[i + 1] != ' ')
            return fail(e, ErrorCode::BadSyntax, ln, "esperado , entre itens");
        i += 2;
    }
    a->type_count = count;
    return true;
}

// ll-RR: duas minusculas, hifen, duas maiusculas.
bool valid_lang(Span s) {
    return s.n == 5 && s.p[0] >= 'a' && s.p[0] <= 'z' && s.p[1] >= 'a' &&
           s.p[1] <= 'z' && s.p[2] == '-' && s.p[3] >= 'A' && s.p[3] <= 'Z' &&
           s.p[4] >= 'A' && s.p[4] <= 'Z';
}

// pos aponta para o inicio de um cabecalho "[...]"; ln e o numero dessa linha.
bool parse_sections(const uint8_t* data, size_t size, size_t pos, uint32_t ln,
                    Manifest* out, ParseError* err) {
    int last = -1;
    while (pos < size) {
        size_t end = pos;
        while (data[end] != '\n') end++;
        Span h{data + pos, end - pos};
        uint32_t hline = ln++;
        pos = end + 1;

        int sec;
        if (eq(h, "[name]")) sec = 0;
        else if (eq(h, "[permission]")) sec = 1;
        else if (eq(h, "[action.home]")) sec = 2;
        else if (eq(h, "[action.open]")) sec = 3;
        else if (eq(h, "[action.send]")) sec = 4;
        else if (h.n > 8 && memcmp(h.p, "[action.", 8) == 0 && h.p[h.n - 1] == ']')
            return failn(err, ErrorCode::UnknownAction, hline, h.p, h.n);
        else
            return failn(err, ErrorCode::BadSyntax, hline, h.p, h.n);

        if (sec <= last) return failn(err, ErrorCode::SectionOutOfOrder, hline, h.p, h.n);
        last = sec;
        if (sec >= 2) {
            Action* a = &out->actions[sec - 2];
            a->present = true;
            if (sec == 2) {
                if (pos < size && data[pos] != '\n')
                    return fail(err, ErrorCode::BadSyntax, ln, "home nao leva conteudo");
            } else {
                if (pos >= size || data[pos] == '\n')
                    return fail(err, ErrorCode::BadSyntax, hline, "secao vazia");
                uint32_t cur = ln++;
                size_t e2 = pos;
                while (data[e2] != '\n') e2++;
                Span l{data + pos, e2 - pos};
                pos = e2 + 1;
                if (l.n < 8 || memcmp(l.p, "types = ", 8) != 0)
                    return fail(err, ErrorCode::BadSyntax, cur, "esperado types = [...]");
                Span v{l.p + 8, l.n - 8};
                if (v.n > 0 && v.p[0] == ' ')
                    return fail(err, ErrorCode::BadWhitespace, cur, "espaco depois do =");
                if (!parse_types(v, a, cur, err)) return false;
                if (pos < size && data[pos] != '\n')
                    return fail(err, ErrorCode::BadSyntax, ln, "so types");
            }
            if (pos < size) {
                pos++;
                ln++;
            }
            continue;
        }
        if (sec == 1) {
            int prev = -1;
            uint8_t count = 0;
            while (pos < size && data[pos] != '\n') {
                uint32_t cur = ln++;
                size_t e2 = pos;
                while (data[e2] != '\n') e2++;
                Span l{data + pos, e2 - pos};
                pos = e2 + 1;
                int k = find(kPerms, 11, l);
                if (k < 0) return failn(err, ErrorCode::UnknownPermission, cur, l.p, l.n);
                if (k == prev) return failn(err, ErrorCode::DuplicatePermission, cur, l.p, l.n);
                if (k < prev) return failn(err, ErrorCode::PermissionOutOfOrder, cur, l.p, l.n);
                prev = k;
                out->permissions |= uint16_t(1u << k);
                count++;
            }
            if (count == 0) return fail(err, ErrorCode::BadSyntax, hline, "secao vazia");
            if (pos < size) {
                pos++;
                ln++;
            }
            continue;
        }

        // [name]: ll-RR = "texto", ordem alfabetica, sem repetidas.
        uint8_t count = 0;
        while (pos < size && data[pos] != '\n') {
            uint32_t cur = ln++;
            size_t e2 = pos;
            while (data[e2] != '\n') e2++;
            Span l{data + pos, e2 - pos};
            pos = e2 + 1;

            size_t sep = 0;
            bool found = false;
            for (; sep + 3 <= l.n; sep++) {
                if (l.p[sep] == ' ' && l.p[sep + 1] == '=' && l.p[sep + 2] == ' ') {
                    found = true;
                    break;
                }
            }
            if (!found) return fail(err, ErrorCode::BadSyntax, cur, "esperado idioma = valor");
            Span tag{l.p, sep};
            Span v{l.p + sep + 3, l.n - sep - 3};
            if (v.n == 0 || v.p[0] == ' ')
                return fail(err, ErrorCode::BadWhitespace, cur, "espaco depois do =");
            if (!valid_lang(tag)) return failn(err, ErrorCode::BadLanguage, cur, tag.p, tag.n);
            if (count > 0) {
                int c = memcmp(out->names[count - 1].lang, tag.p, kLangTag);
                if (c == 0) return failn(err, ErrorCode::DuplicateKey, cur, tag.p, tag.n);
                if (c > 0) return failn(err, ErrorCode::KeyOutOfOrder, cur, tag.p, tag.n);
            }
            if (count >= kMaxLangs) return fail(err, ErrorCode::TooManyItems, cur, "mais de 16 idiomas");
            if (!check_name(v, out->names[count].name, cur, err)) return false;
            memcpy(out->names[count].lang, tag.p, kLangTag);
            out->names[count].lang[kLangTag] = 0;
            count++;
        }
        if (count == 0) return fail(err, ErrorCode::BadSyntax, hline, "secao vazia");
        out->name_count = count;
        if (pos < size) {  // pula a linha em branco; depois dela vem um cabecalho
            pos++;
            ln++;
        }
    }
    return true;
}

}  // namespace

bool parse_manifest(const uint8_t* data, size_t size, Manifest* out, ParseError* err) {
    if (!check_manifest_text(data, size, err)) return false;
    memset(out, 0, sizeof *out);

    bool seen[KCount] = {};
    int next = 0;
    uint32_t ln = 0;
    bool has_section = false;
    uint32_t sec_line = 0;
    size_t sec_pos = 0;

    for (size_t pos = 0; pos < size;) {
        size_t end = pos;
        while (data[end] != '\n') end++;
        const uint8_t* s = data + pos;
        size_t len = end - pos;
        pos = end + 1;
        ln++;

        if (len == 0 || s[0] == '[') {
            has_section = true;
            sec_line = (len == 0) ? ln + 1 : ln;
            sec_pos = (len == 0) ? pos : size_t(s - data);
            break;
        }

        size_t sep = 0;
        bool found = false;
        for (; sep + 3 <= len; sep++) {
            if (s[sep] == ' ' && s[sep + 1] == '=' && s[sep + 2] == ' ') { found = true; break; }
        }
        if (!found) return fail(err, ErrorCode::BadSyntax, ln, "esperado chave = valor");
        Span key{s, sep};
        Span v{s + sep + 3, len - sep - 3};
        for (size_t i = 0; i < key.n; i++)
            if (key.p[i] == ' ') return fail(err, ErrorCode::BadWhitespace, ln, "espaco na chave");
        if (v.n == 0 || v.p[0] == ' ')
            return fail(err, ErrorCode::BadWhitespace, ln, "espaco depois do =");

        int k = find(kKeyNames, KCount, key);
        if (k < 0) return failn(err, ErrorCode::UnknownKey, ln, key.p, key.n);
        if (seen[k]) return fail(err, ErrorCode::DuplicateKey, ln, kKeyNames[k]);
        if (k != next) {
            if (!(next == KIcon && k == KLicense)) {
                const char* expected = next < KCount ? kKeyNames[next] : "secao ou fim";
                return fail_order(err, ln, expected, key);
            }
        }
        seen[k] = true;
        next = k + 1;

        Span in{nullptr, 0};
        uint32_t x = 0;
        switch (k) {
        case KFormat:
            if (!parse_uint(v, 1, &x) || x != 1)
                return fail(err, ErrorCode::BadValue, ln, "format: so 1");
            out->format = 1;
            break;
        case KId:
            if (!need_string(v, &in, ErrorCode::BadId, ln, err)) return false;
            if (!valid_id(in)) return fail(err, ErrorCode::BadId, ln, "id invalido");
            copy(out->id, in);
            break;
        case KName:
            if (!check_name(v, out->name, ln, err)) return false;
            break;
        case KVersion:
            if (!need_string(v, &in, ErrorCode::BadVersion, ln, err)) return false;
            if (!parse_version(in, out->version))
                return fail(err, ErrorCode::BadVersion, ln, "esperado N.N.N");
            break;
        case KArch:
            if (!need_string(v, &in, ErrorCode::BadValue, ln, err)) return false;
            if (!eq(in, "aarch64")) return fail(err, ErrorCode::BadValue, ln, "architecture: so aarch64");
            break;
        case KType:
            if (!need_string(v, &in, ErrorCode::BadValue, ln, err)) return false;
            if (!eq(in, "app")) return fail(err, ErrorCode::BadValue, ln, "type: so app");
            break;
        case KApiMin:
            if (!parse_uint(v, 999999, &x) || x < 1)
                return fail(err, ErrorCode::BadValue, ln, "api_min: 1 a 999999");
            out->api_min = x;
            break;
        case KApiTarget:
            if (!parse_uint(v, 999999, &x) || x < 1)
                return fail(err, ErrorCode::BadValue, ln, "api_target: 1 a 999999");
            if (x < out->api_min) return fail(err, ErrorCode::ApiTargetBelowMin, ln, "api_target");
            out->api_target = x;
            break;
        case KCategory: {
            if (!need_string(v, &in, ErrorCode::BadValue, ln, err)) return false;
            int c = find(kCategories, int(sizeof kCategories / sizeof *kCategories), in);
            if (c < 0) return failn(err, ErrorCode::UnknownCategory, ln, in.p, in.n);
            out->category = Category(c);
            break;
        }
        case KExecutable:
        case KIcon: {
            if (!need_string(v, &in, ErrorCode::BadPath, ln, err)) return false;
            if (in.n > kMaxPath) return fail(err, ErrorCode::ValueTooLong, ln, "caminho > 128 bytes");
            if (!valid_path(in)) return fail(err, ErrorCode::BadPath, ln, kKeyNames[k]);
            if (k == KExecutable) {
                copy(out->executable, in);
            } else {
                out->has_icon = true;
                copy(out->icon, in);
            }
            break;
        }
        case KLicense: {
            if (!need_string(v, &in, ErrorCode::BadValue, ln, err)) return false;
            int l = find(kLicenses, int(sizeof kLicenses / sizeof *kLicenses), in);
            if (l < 0) return failn(err, ErrorCode::UnknownLicense, ln, in.p, in.n);
            out->license = License(l);
            break;
        }
        }
    }

    for (int k = 0; k < KCount; k++)
        if (!seen[k] && k != KIcon) return fail(err, ErrorCode::MissingKey, 0, kKeyNames[k]);

    if (has_section) return parse_sections(data, size, sec_pos, sec_line, out, err);
    return true;
}
