// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "manifest.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static Manifest m;

static const char* base[12] = {
    "format = 1", "id = \"br.exemplo.app\"", "name = \"Calculator\"",
    "version = \"1.2.3\"", "architecture = \"aarch64\"", "type = \"app\"",
    "api_min = 1", "api_target = 2", "category = \"tools\"",
    "executable = \"bin/calc\"", "icon = \"icon.png\"", "license = \"GPL-2.0-only\""};

struct T {
    const char* l[16];
    int n;
};

static T basic() {
    T t;
    for (int i = 0; i < 12; i++) t.l[i] = base[i];
    t.n = 12;
    return t;
}

static void remove_line(T& t, int idx) {
    for (int i = idx; i + 1 < t.n; i++) t.l[i] = t.l[i + 1];
    t.n--;
}

static char buf[4096];
static const char* join(const T& t) {
    buf[0] = 0;
    for (int i = 0; i < t.n; i++) {
        strcat(buf, t.l[i]);
        strcat(buf, "\n");
    }
    return buf;
}

static char tmp[600];
static const char* rep(const char* pre, const char* unit, int n, const char* post) {
    tmp[0] = 0;
    strcat(tmp, pre);
    for (int i = 0; i < n; i++) strcat(tmp, unit);
    strcat(tmp, post);
    return tmp;
}

static bool run(const char* text, ParseError* e) {
    memset(e, 0, sizeof *e);
    return parse_manifest((const uint8_t*)text, strlen(text), &m, e);
}

static void good(const char* name, const char* text) {
    ParseError e;
    if (run(text, &e)) {
        printf("ok %s\n", name);
    } else {
        printf("FALHOU %s: codigo=%d linha=%u (%s)\n", name, int(e.code), e.line, e.detail);
        failures++;
    }
}

static void bad(const char* name, const char* text, ErrorCode code, uint32_t line) {
    ParseError e;
    if (!run(text, &e)) {
        if (e.code == code && e.line == line) {
            printf("ok %s\n", name);
            return;
        }
        printf("FALHOU %s: codigo=%d linha=%u (%s)\n", name, int(e.code), e.line, e.detail);
    } else {
        printf("FALHOU %s: foi aceito\n", name);
    }
    failures++;
}

// Troca a linha idx por repl e espera erro na linha idx+1.
static void bad_at(const char* name, int idx, const char* repl, ErrorCode code) {
    T t = basic();
    t.l[idx] = repl;
    bad(name, join(t), code, uint32_t(idx + 1));
}

static void good_at(const char* name, int idx, const char* repl) {
    T t = basic();
    t.l[idx] = repl;
    good(name, join(t));
}

int main() {
    T t = basic();
    good("completo", join(t));
    {
        ParseError e;
        run(join(t), &e);
        bool f = m.format == 1 && strcmp(m.id, "br.exemplo.app") == 0 &&
                 strcmp(m.name, "Calculator") == 0 && m.version[0] == 1 &&
                 m.version[1] == 2 && m.version[2] == 3 && m.api_min == 1 &&
                 m.api_target == 2 && m.category == Category::Tools &&
                 strcmp(m.executable, "bin/calc") == 0 && m.has_icon &&
                 strcmp(m.icon, "icon.png") == 0 && m.license == License::Gpl2Only;
        if (f) printf("ok campos preenchidos\n");
        else { printf("FALHOU campos preenchidos\n"); failures++; }
    }
    t = basic();
    t.l[10] = base[11];
    t.n = 11;
    good("sem-icon", join(t));
    {
        ParseError e;
        run(join(t), &e);
        if (!m.has_icon) printf("ok has_icon falso\n");
        else { printf("FALHOU has_icon falso\n"); failures++; }
    }

    // ordem, desconhecida, repetida, faltando
    t = basic(); { const char* x = t.l[1]; t.l[1] = t.l[2]; t.l[2] = x; }
    bad("id-name-trocados", join(t), ErrorCode::KeyOutOfOrder, 2);
    bad_at("chave-desconhecida", 3, "foo = 1", ErrorCode::UnknownKey);
    bad_at("chave-repetida", 3, base[2], ErrorCode::DuplicateKey);
    t = basic(); remove_line(t, 3);
    bad("sem-version", join(t), ErrorCode::KeyOutOfOrder, 4);
    t = basic(); { const char* x = t.l[10]; t.l[10] = t.l[11]; t.l[11] = x; }
    bad("icon-depois-license", join(t), ErrorCode::KeyOutOfOrder, 12);
    t = basic(); t.n = 11;
    bad("sem-license", join(t), ErrorCode::MissingKey, 0);
    t = basic(); t.n = 10;
    bad("sem-icon-nem-license", join(t), ErrorCode::MissingKey, 0);

    // sintaxe
    bad_at("sem-espacos", 0, "format=1", ErrorCode::BadSyntax);
    bad_at("espaco-duplo-chave", 0, "format  = 1", ErrorCode::BadWhitespace);
    bad_at("espaco-duplo-valor", 0, "format =  1", ErrorCode::BadWhitespace);

    // format
    bad_at("format-2", 0, "format = 2", ErrorCode::BadValue);
    bad_at("format-texto", 0, "format = \"1\"", ErrorCode::BadValue);
    bad_at("format-zero-esq", 0, "format = 01", ErrorCode::BadValue);

    // id
    good_at("id-ok-underscore", 1, "id = \"org.fossstudio.calc_2\"");
    bad_at("id-maiuscula", 1, "id = \"Br.exemplo.app\"", ErrorCode::BadId);
    bad_at("id-uma-parte", 1, "id = \"app\"", ErrorCode::BadId);
    bad_at("id-hifen", 1, "id = \"br.meu-app.calc\"", ErrorCode::BadId);
    bad_at("id-parte-vazia", 1, "id = \"br..app\"", ErrorCode::BadId);
    bad_at("id-parte-digito", 1, "id = \"br.1app\"", ErrorCode::BadId);
    bad_at("id-ponto-fim", 1, "id = \"br.app.\"", ErrorCode::BadId);
    bad_at("id-sem-aspas", 1, "id = br.exemplo.app", ErrorCode::BadId);
    bad_at("id-65-bytes", 1, rep("id = \"br.", "a", 62, "\""), ErrorCode::BadId);
    good_at("id-64-bytes", 1, rep("id = \"br.", "a", 61, "\""));

    // name
    good_at("name-32-acentos", 2, rep("name = \"", "\xC3\xA9", 32, "\""));
    bad_at("name-33", 2, rep("name = \"", "a", 33, "\""), ErrorCode::ValueTooLong);
    bad_at("name-vazio", 2, "name = \"\"", ErrorCode::BadName);
    bad_at("name-espaco-comeco", 2, "name = \" a\"", ErrorCode::BadName);
    bad_at("name-espaco-fim", 2, "name = \"a \"", ErrorCode::BadName);
    bad_at("name-espaco-duplo", 2, "name = \"a  b\"", ErrorCode::BadName);
    bad_at("name-barra", 2, "name = \"a\\b\"", ErrorCode::BadName);
    bad_at("name-sem-aspas", 2, "name = Calculator", ErrorCode::BadName);

    // version
    good_at("version-max", 3, "version = \"2026810.2026810.2026810\"");
    bad_at("version-acima", 3, "version = \"2026811.0.0\"", ErrorCode::BadVersion);
    bad_at("version-zero-esq", 3, "version = \"1.02.3\"", ErrorCode::BadVersion);
    bad_at("version-duas-partes", 3, "version = \"1.2\"", ErrorCode::BadVersion);
    bad_at("version-quatro-partes", 3, "version = \"1.2.3.4\"", ErrorCode::BadVersion);
    bad_at("version-sufixo", 3, "version = \"1.2.3-beta\"", ErrorCode::BadVersion);
    bad_at("version-vazia-parte", 3, "version = \"1..3\"", ErrorCode::BadVersion);

    // architecture e type
    bad_at("arch-x86", 4, "architecture = \"x86_64\"", ErrorCode::BadValue);
    bad_at("type-lib", 5, "type = \"lib\"", ErrorCode::BadValue);

    // api
    bad_at("api_min-zero", 6, "api_min = 0", ErrorCode::BadValue);
    bad_at("api_min-texto", 6, "api_min = \"1\"", ErrorCode::BadValue);
    t = basic(); t.l[6] = "api_min = 3"; t.l[7] = "api_target = 2";
    bad("api_target-abaixo", join(t), ErrorCode::ApiTargetBelowMin, 8);
    t = basic(); t.l[6] = "api_min = 3"; t.l[7] = "api_target = 3";
    good("api_target-igual", join(t));

    // category e license
    bad_at("categoria-desconhecida", 8, "category = \"foo\"", ErrorCode::UnknownCategory);
    bad_at("categoria-maiuscula", 8, "category = \"Games\"", ErrorCode::UnknownCategory);
    good_at("categoria-other", 8, "category = \"other\"");
    bad_at("licenca-desconhecida", 11, "license = \"WTFPL\"", ErrorCode::UnknownLicense);
    bad_at("licenca-expressao", 11, "license = \"MIT OR ISC\"", ErrorCode::UnknownLicense);
    good_at("licenca-proprietary", 11, "license = \"proprietary\"");

    // caminhos
    good_at("path-128", 9, rep("executable = \"", "a", 128, "\""));
    bad_at("path-129", 9, rep("executable = \"", "a", 129, "\""), ErrorCode::ValueTooLong);
    bad_at("path-absoluto", 9, "executable = \"/bin/calc\"", ErrorCode::BadPath);
    bad_at("path-ponto-ponto", 9, "executable = \"../calc\"", ErrorCode::BadPath);
    bad_at("path-ponto", 9, "executable = \"a/./b\"", ErrorCode::BadPath);
    bad_at("path-barra-dupla", 9, "executable = \"bin//calc\"", ErrorCode::BadPath);
    bad_at("path-barra-fim", 9, "executable = \"bin/\"", ErrorCode::BadPath);
    bad_at("path-maiuscula", 9, "executable = \"Bin/calc\"", ErrorCode::BadPath);
    bad_at("path-espaco", 9, "executable = \"bin/my calc\"", ErrorCode::BadPath);
    bad_at("icon-invalido", 10, "icon = \"../i.png\"", ErrorCode::BadPath);

    // secoes: ainda nao suportadas (etapa 3)
    t = basic();
    t.l[12] = "";
    t.l[13] = "[name]";
    t.l[14] = "pt-BR = \"x\"";
    t.n = 15;
    bad("secao-etapa3", join(t), ErrorCode::BadSyntax, 14);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
