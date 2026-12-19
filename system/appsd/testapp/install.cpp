// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "testapp_install.h"

#include "registry.h"  // sdk/app/lib

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

bool mkdir_mode(const char* p, mode_t mode) {
    if (mkdir(p, mode) != 0 && errno != EEXIST) return false;
    return chmod(p, mode) == 0;  // o umask nao decide o modo
}

bool copy_file(const char* from, const char* to, mode_t mode) {
    const int in = open(from, O_RDONLY | O_CLOEXEC);
    if (in < 0) return false;
    const int out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, mode);
    if (out < 0) {
        close(in);
        return false;
    }
    bool ok = true;
    char buf[65536];
    for (;;) {
        const ssize_t n = read(in, buf, sizeof buf);
        if (n < 0) { ok = false; break; }
        if (n == 0) break;
        for (ssize_t off = 0; off < n;) {
            const ssize_t w = write(out, buf + off, size_t(n - off));
            if (w <= 0) { ok = false; break; }
            off += w;
        }
        if (!ok) break;
    }
    close(in);
    if (close(out) != 0) ok = false;
    return ok && chmod(to, mode) == 0;
}

// Id simples: letras, digitos, ponto, hifen e sublinhado, sem barra e sem "..".
bool id_ok(const char* id) {
    if (!id || !*id || strlen(id) > 100 || id[0] == '.' || strstr(id, "..")) return false;
    for (const char* p = id; *p; p++) {
        const char c = *p;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')) return false;
    }
    return true;
}

// Nome para o manifesto: sem aspas, barra invertida nem caractere de controle (vai entre aspas no TOML).
bool name_ok(const char* n) {
    if (!n || !*n || strlen(n) > 100) return false;
    for (const char* p = n; *p; p++) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 0x20 || c == 0x7f || c == '"' || c == '\\') return false;
    }
    return true;
}

const char* kKeyHex = "0000000000000000000000000000000000000000000000000000000000000000";

}  // namespace

const char* testapp_install(const char* root, const char* id, uint32_t uid, const char* exe_path, const char* perms, const char* name) {
    if (!name) name = "Teste";
    if (!name_ok(name)) return "nome invalido";
    if (!root || root[0] != '/' || strlen(root) > 400) return "raiz precisa ser um caminho absoluto";
    if (!id_ok(id)) return "id invalido";
    if (uid < 10000 || uid > 19999) return "uid fora da faixa de apps (10000 a 19999)";
    if (!exe_path || !*exe_path) return "falta o executavel";
    struct stat st;
    if (stat(root, &st) != 0 || !S_ISDIR(st.st_mode)) return "a raiz nao existe";
    if (stat(exe_path, &st) != 0 || !S_ISREG(st.st_mode)) return "o executavel nao existe";

    if (reg_init(root) != RegError::Ok) return "reg_init falhou";

    AppRecord rec;
    memset(&rec, 0, sizeof rec);
    rec.uid = uid;
    rec.version[0] = 1;
    memcpy(rec.key_hex, kKeyHex, 65);
    rec.state = AppState::Installed;
    if (reg_write_app(root, id, rec) != RegError::Ok) return "gravar o registro falhou";

    // perms: linhas de permissao; a linha "[action.home]" vira a secao da acao (depois das permissoes, separada por linha em branco)
    char plines[400] = "";
    bool home = false;
    for (const char* q = perms ? perms : ""; *q;) {
        const char* e = strchr(q, '\n');
        const size_t len = e ? size_t(e - q) : strlen(q);
        if (len == 13 && memcmp(q, "[action.home]", 13) == 0) {
            home = true;
        } else if (len > 0) {
            if (strlen(plines) + len + 1 >= sizeof plines) return "permissoes demais";
            strncat(plines, q, len);
            strcat(plines, "\n");
        }
        q += len + (e ? 1 : 0);
    }
    char text[1200];
    const int n = snprintf(text, sizeof text,
                           "format = 1\nid = \"%s\"\nname = \"%s\"\nversion = \"1.0.0\"\narchitecture = \"aarch64\"\n"
                           "type = \"app\"\napi_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"bin/app\"\n"
                           "license = \"MIT\"\n%s%s%s",
                           id, name, *plines ? "\n[permission]\n" : "", plines, home ? "\n[action.home]\n" : "");
    if (n <= 0 || size_t(n) >= sizeof text) return "manifesto grande demais";
    if (reg_write_manifest(root, id, reinterpret_cast<const uint8_t*>(text), size_t(n)) != RegError::Ok) return "gravar o manifesto falhou";

    char p[700];
    const char* sub[] = {"apps", "apps/%s", "apps/%s/current", "apps/%s/current/bin"};
    for (int i = 0; i < 4; i++) {
        char rel[300];
        snprintf(rel, sizeof rel, sub[i], id);
        snprintf(p, sizeof p, "%s/%s", root, rel);
        if (!mkdir_mode(p, 0755)) return "criar as pastas do app falhou";
    }
    snprintf(p, sizeof p, "%s/apps/%s/current/bin/app", root, id);
    if (!copy_file(exe_path, p, 0755)) return "copiar o executavel falhou";
    snprintf(p, sizeof p, "%s/data", root);
    if (!mkdir_mode(p, 0755)) return "criar data falhou";
    snprintf(p, sizeof p, "%s/data/%s", root, id);
    if (!mkdir_mode(p, 0777)) return "criar a pasta de dados falhou";
    return nullptr;
}
