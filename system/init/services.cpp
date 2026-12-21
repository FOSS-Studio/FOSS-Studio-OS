// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "services.h"

#include <fcntl.h>
#include <linux/capability.h>
#include <string.h>
#include <unistd.h>

namespace {

constexpr size_t kLineMax = 1024;
constexpr size_t kTokMax = 24;

bool valid_name(const char* s) {
    const size_t n = strlen(s);
    if (n == 0 || n > kSvcNameMax || s[0] < 'a' || s[0] > 'z') return false;
    for (size_t i = 0; i < n; i++) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}

// Caminho absoluto sem "//", "." nem ".." e sem barra no fim, com o prefixo pedido.
bool safe_path(const char* p, const char* prefix, size_t cap) {
    const size_t n = strlen(p), pn = strlen(prefix);
    if (n == 0 || n >= cap || n <= pn || strncmp(p, prefix, pn) != 0 || p[n - 1] == '/') return false;
    for (size_t i = 0; i < n; i++)
        if (uint8_t(p[i]) < 0x21 || uint8_t(p[i]) == 0x7f) return false;
    size_t i = 1;
    while (i < n) {
        size_t j = i;
        while (j < n && p[j] != '/') j++;
        const size_t len = j - i;
        if (len == 0 || (len == 1 && p[i] == '.') || (len == 2 && p[i] == '.' && p[i + 1] == '.')) return false;
        i = j + 1;
    }
    return true;
}

bool parse_uint(const char* s, uint32_t max, uint32_t* out) {
    const size_t n = strlen(s);
    if (n == 0 || n > 9 || (n > 1 && s[0] == '0')) return false;
    uint64_t v = 0;
    for (size_t i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') return false;
        v = v * 10 + uint64_t(s[i] - '0');
    }
    if (v > max) return false;
    *out = uint32_t(v);
    return true;
}

bool cap_number(const char* name, int* cap) {
    if (strcmp(name, "setuid") == 0) *cap = CAP_SETUID;
    else if (strcmp(name, "setgid") == 0) *cap = CAP_SETGID;
    else if (strcmp(name, "kill") == 0) *cap = CAP_KILL;
    else if (strcmp(name, "chown") == 0) *cap = CAP_CHOWN;
    else if (strcmp(name, "dac_override") == 0) *cap = CAP_DAC_OVERRIDE;
    else if (strcmp(name, "fowner") == 0) *cap = CAP_FOWNER;
    else return false;
    return true;
}

// Separa value em itens por ','; chama f(item) para cada um; false se algum f falhar ou
// houver item vazio.
template <class F> bool each_item(char* value, F f) {
    if (!*value) return false;
    char* p = value;
    for (;;) {
        char* e = strchr(p, ',');
        if (e) *e = 0;
        if (!*p || !f(p)) return false;
        if (!e) return true;
        p = e + 1;
    }
}

SvcError parse_line(char* line, const UidTable& uids, ServiceSpec* sp) {
    char* tok[kTokMax];
    size_t nt = 0;
    for (char* p = line; *p;) {
        while (*p == ' ' || *p == '\t') *p++ = 0;
        if (!*p) break;
        if (nt == kTokMax) return SvcError::TooManyArgs;
        tok[nt++] = p;
        while (*p && *p != ' ' && *p != '\t') p++;
    }
    memset(sp, 0, sizeof *sp);
    if (nt < 3) return SvcError::BadLine;  // nome, "--" e executavel
    if (!valid_name(tok[0])) return SvcError::BadName;
    memcpy(sp->name, tok[0], strlen(tok[0]) + 1);

    size_t i = 1;
    bool have_root = false, have_caps = false, have_nofile = false, have_delegate = false, have_dev = false, have_own = false, have_tty = false;
    for (; i < nt && strcmp(tok[i], "--") != 0; i++) {
        char* t = tok[i];
        char* eq = strchr(t, '=');
        if (!eq) {
            if (strcmp(t, "root") != 0 || have_root) return SvcError::BadOption;
            have_root = true;
            continue;
        }
        *eq = 0;
        char* v = eq + 1;
        if (strcmp(t, "caps") == 0) {
            if (have_caps) return SvcError::BadOption;
            have_caps = true;
            if (!each_item(v, [&](const char* c) {
                    int n;
                    if (!cap_number(c, &n)) return false;
                    sp->caps |= uint64_t(1) << n;
                    return true;
                }))
                return SvcError::BadCap;
        } else if (strcmp(t, "nofile") == 0) {
            if (have_nofile) return SvcError::BadOption;
            have_nofile = true;
            if (!parse_uint(v, kSvcNofileMax, &sp->nofile) || sp->nofile == 0) return SvcError::BadNofile;
        } else if (strcmp(t, "delegate") == 0) {
            if (have_delegate) return SvcError::BadOption;
            have_delegate = true;
            if (!valid_name(v)) return SvcError::BadDelegate;
            memcpy(sp->delegate, v, strlen(v) + 1);
        } else if (strcmp(t, "dev") == 0) {
            if (have_dev) return SvcError::BadOption;
            have_dev = true;
            if (!each_item(v, [&](const char* d) {
                    if (sp->ndev == kSvcDevMax || !safe_path(d, "/dev/", sizeof sp->dev[0])) return false;
                    memcpy(sp->dev[sp->ndev++], d, strlen(d) + 1);
                    return true;
                }))
                return SvcError::BadDev;
        } else if (strcmp(t, "own") == 0) {
            if (have_own) return SvcError::BadOption;
            have_own = true;
            if (!each_item(v, [&](char* d) {
                    size_t n = strlen(d);
                    const bool tree = n > 2 && d[n - 2] == '/' && d[n - 1] == '*';
                    if (tree) d[n - 2] = 0;
                    const bool in_data = strcmp(d, "/data") == 0 || strncmp(d, "/data/", 6) == 0;
                    const bool in_apps = strcmp(d, "/apps") == 0 || strncmp(d, "/apps/", 6) == 0;
                    if (sp->nown == kSvcOwnMax || strchr(d, '*') || !(in_data || in_apps) || !safe_path(d, "/", sizeof sp->own[0])) return false;
                    for (uint32_t k = 0; k < sp->nown; k++)
                        if (strcmp(sp->own[k], d) == 0) return false;
                    memcpy(sp->own[sp->nown], d, strlen(d) + 1);
                    sp->own_tree[sp->nown++] = tree;
                    return true;
                }))
                return SvcError::BadOwn;
        } else if (strcmp(t, "tty") == 0) {
            if (have_tty) return SvcError::BadOption;
            have_tty = true;
            if (!safe_path(v, "/dev/", sizeof sp->tty)) return SvcError::BadTty;
            memcpy(sp->tty, v, strlen(v) + 1);
        } else {
            return SvcError::BadOption;
        }
    }
    if (i >= nt) return SvcError::BadLine;  // sem "--"
    i++;                                    // pula o "--"
    if (i >= nt) return SvcError::BadExe;
    if (nt - i > kSvcArgMax) return SvcError::TooManyArgs;
    for (; i < nt; i++) {
        const bool first = sp->argc == 0;
        if (strlen(tok[i]) > kSvcStrMax) return SvcError::BadExe;
        if (first && !safe_path(tok[i], "/", kSvcStrMax + 1)) return SvcError::BadExe;
        for (const char* c = tok[i]; *c; c++)
            if (uint8_t(*c) < 0x21 || uint8_t(*c) == 0x7f) return SvcError::BadLine;
        memcpy(sp->argv[sp->argc++], tok[i], strlen(tok[i]) + 1);
    }

    if (have_root) {
        if (have_caps || have_delegate || have_own) return SvcError::BadOption;  // sem uid para entregar nada
        sp->root = true;
        sp->uid = sp->gid = 0;
    } else {
        uint32_t uid = 0;
        if (!uid_table_get(uids, sp->name, &uid)) return SvcError::NoUid;
        if (uid == 0) return SvcError::BadUid;
        sp->uid = sp->gid = uid;
    }
    return SvcError::Ok;
}

}  // namespace

SvcError services_parse(const char* text, size_t n, const UidTable& uids, ServiceTable* out, size_t* bad_line) {
    out->n = 0;
    if (bad_line) *bad_line = 0;
    if (n > kSvcFileMax) return SvcError::TooBig;
    size_t lineno = 0, pos = 0;
    while (pos < n) {
        size_t e = pos;
        while (e < n && text[e] != '\n') e++;
        lineno++;
        const size_t len = e - pos;
        char line[kLineMax + 1];
        auto fail = [&](SvcError err) {
            out->n = 0;
            if (bad_line) *bad_line = lineno;
            return err;
        };
        if (len > kLineMax) return fail(SvcError::BadLine);
        memcpy(line, text + pos, len);
        line[len] = 0;
        pos = e + 1;
        if (memchr(line, 0, len)) return fail(SvcError::BadLine);
        if (char* h = strchr(line, '#')) *h = 0;
        size_t l = strlen(line);
        while (l > 0 && (line[l - 1] == '\r' || line[l - 1] == ' ' || line[l - 1] == '\t')) line[--l] = 0;
        char* p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) continue;
        if (out->n == kSvcMax) return fail(SvcError::TooMany);
        ServiceSpec* sp = &out->s[out->n];
        const SvcError err = parse_line(p, uids, sp);
        if (err != SvcError::Ok) return fail(err);
        for (size_t k = 0; k < out->n; k++)
            if (strcmp(out->s[k].name, sp->name) == 0) return fail(SvcError::DupName);
        out->n++;
    }
    return SvcError::Ok;
}

SvcError services_load(const char* path, const UidTable& uids, ServiceTable* out, size_t* bad_line) {
    out->n = 0;
    if (bad_line) *bad_line = 0;
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return SvcError::Io;
    static char buf[kSvcFileMax + 1];
    size_t n = 0;
    for (;;) {
        const ssize_t r = read(fd, buf + n, sizeof buf - n);
        if (r < 0) {
            close(fd);
            return SvcError::Io;
        }
        if (r == 0) break;
        n += size_t(r);
        if (n > kSvcFileMax) {
            close(fd);
            return SvcError::TooBig;
        }
    }
    close(fd);
    return services_parse(buf, n, uids, out, bad_line);
}

const ServiceSpec* services_find(const ServiceTable& t, const char* name) {
    for (size_t i = 0; i < t.n; i++)
        if (strcmp(t.s[i].name, name) == 0) return &t.s[i];
    return nullptr;
}

const char* services_error_str(SvcError e) {
    switch (e) {
        case SvcError::Ok: return "ok";
        case SvcError::Io: return "nao leu o arquivo";
        case SvcError::TooBig: return "arquivo grande demais";
        case SvcError::TooMany: return "servicos demais";
        case SvcError::BadLine: return "linha mal formada";
        case SvcError::BadName: return "nome ruim";
        case SvcError::DupName: return "nome repetido";
        case SvcError::NoUid: return "nome fora de etc/uids (use root se for de proposito)";
        case SvcError::BadUid: return "uid 0 em etc/uids: use a opcao root";
        case SvcError::BadOption: return "opcao desconhecida, repetida ou fora de lugar";
        case SvcError::BadCap: return "capability desconhecida (so setuid, setgid, kill)";
        case SvcError::BadNofile: return "nofile ruim";
        case SvcError::BadDev: return "dev ruim";
        case SvcError::BadOwn: return "own ruim";
        case SvcError::BadTty: return "tty ruim";
        case SvcError::BadDelegate: return "delegate ruim";
        case SvcError::BadExe: return "executavel ruim (caminho absoluto, sem .. nem //)";
        case SvcError::TooManyArgs: return "argumentos demais";
    }
    return "?";
}

const char* services_fallback_text() { return "shell root tty=/dev/ttyAMA0 -- /bin/sh\n"; }
