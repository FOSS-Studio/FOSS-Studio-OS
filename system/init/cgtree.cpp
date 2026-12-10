// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "cgtree.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

namespace {

const char* const kWanted[] = {"memory", "cpu", "pids"};
const char kEnable[] = "+memory +cpu +pids";

bool valid_name(const char* s) {
    const size_t n = s ? strlen(s) : 0;
    if (n == 0 || n > 31 || s[0] < 'a' || s[0] > 'z') return false;
    for (size_t i = 0; i < n; i++) {
        const char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}

bool valid_root(const char* p) {
    const size_t n = p ? strlen(p) : 0;
    if (n < 2 || n > 200 || p[0] != '/' || p[n - 1] == '/') return false;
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

bool has_word(const char* text, const char* word) {
    const size_t wn = strlen(word);
    for (const char* p = text; *p;) {
        while (*p == ' ' || *p == '\n' || *p == '\t') p++;
        const char* e = p;
        while (*e && *e != ' ' && *e != '\n' && *e != '\t') e++;
        if (size_t(e - p) == wn && strncmp(p, word, wn) == 0) return true;
        p = e;
    }
    return false;
}

CgTreeResult result(CgTreeError code, int err, const char* what = "") {
    CgTreeResult r;
    r.code = code;
    r.err = err;
    snprintf(r.what, sizeof r.what, "%s", what);
    return r;
}

}  // namespace

CgTreeResult cgtree_prepare(InitFs& fs, const char* cgroot, const char* base, const char* leaf, uint32_t uid,
                            uint32_t gid) {
    if (!valid_root(cgroot) || !valid_name(base) || !valid_name(leaf)) return result(CgTreeError::BadPath, EINVAL);
    char p[256], q[320];

    snprintf(p, sizeof p, "%.200s/cgroup.controllers", cgroot);
    char avail[256];
    size_t n = 0;
    int e = fs.read_file(p, avail, sizeof avail, &n);
    if (e != 0) return result(CgTreeError::Controllers, e, p);
    for (const char* w : kWanted)
        if (!has_word(avail, w)) return result(CgTreeError::Missing, ENOENT, w);

    snprintf(p, sizeof p, "%.200s/cgroup.subtree_control", cgroot);
    if ((e = fs.write_file(p, kEnable)) != 0) return result(CgTreeError::EnableRoot, e, p);

    snprintf(p, sizeof p, "%.200s/%.31s", cgroot, base);
    if ((e = fs.make_dir(p, 0755)) != 0 && e != EEXIST) return result(CgTreeError::MakeBase, e, p);
    snprintf(q, sizeof q, "%.255s/cgroup.subtree_control", p);
    if ((e = fs.write_file(q, kEnable)) != 0) return result(CgTreeError::EnableBase, e, q);

    snprintf(q, sizeof q, "%.255s/%.31s", p, leaf);
    if ((e = fs.make_dir(q, 0755)) != 0 && e != EEXIST) return result(CgTreeError::MakeLeaf, e, q);

    // a entrega: a pasta e os tres arquivos que o kernel manda entregar ao delegado
    if ((e = fs.change_owner(p, uid, gid)) != 0) return result(CgTreeError::Chown, e, p);
    static const char* const files[] = {"cgroup.procs", "cgroup.subtree_control", "cgroup.threads"};
    for (const char* f : files) {
        snprintf(q, sizeof q, "%.255s/%.31s", p, f);
        e = fs.change_owner(q, uid, gid);
        if (e != 0 && !(e == ENOENT && strcmp(f, "cgroup.threads") == 0)) return result(CgTreeError::Chown, e, q);
    }
    return result(CgTreeError::Ok, 0);
}

const char* cgtree_error_str(CgTreeError e) {
    switch (e) {
        case CgTreeError::Ok: return "ok";
        case CgTreeError::BadPath: return "caminho ou nome fora das regras";
        case CgTreeError::Controllers: return "nao leu cgroup.controllers";
        case CgTreeError::Missing: return "falta um controlador no kernel";
        case CgTreeError::EnableRoot: return "nao ligou os controladores na raiz";
        case CgTreeError::MakeBase: return "nao criou a pasta base";
        case CgTreeError::EnableBase: return "nao ligou os controladores na pasta base";
        case CgTreeError::MakeLeaf: return "nao criou a pasta do servico";
        case CgTreeError::Chown: return "nao entregou a pasta ao servico";
    }
    return "?";
}
