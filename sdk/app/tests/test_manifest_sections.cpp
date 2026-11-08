// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "manifest.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static Manifest m;

// 12 linhas: a linha 13 sera o branco e a 14 o cabecalho da primeira secao.
static const char* kBase =
    "format = 1\n"
    "id = \"br.exemplo.app\"\n"
    "name = \"Calculator\"\n"
    "version = \"1.2.3\"\n"
    "architecture = \"aarch64\"\n"
    "type = \"app\"\n"
    "api_min = 1\n"
    "api_target = 2\n"
    "category = \"tools\"\n"
    "executable = \"bin/calc\"\n"
    "icon = \"icon.png\"\n"
    "license = \"GPL-2.0-only\"\n";

static char buf[8192];
static const char* with(const char* extra) {
    strcpy(buf, kBase);
    strcat(buf, extra);
    return buf;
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

static void check(const char* name, bool cond) {
    if (cond) {
        printf("ok %s\n", name);
    } else {
        printf("FALHOU %s\n", name);
        failures++;
    }
}

static char extra[2048];

// "\n[name]\npt-BR = \"" + n repeticoes de unit + "\"\n"
static const char* name_with(const char* unit, int n) {
    strcpy(extra, "\n[name]\npt-BR = \"");
    for (int i = 0; i < n; i++) strcat(extra, unit);
    strcat(extra, "\"\n");
    return with(extra);
}

static const char* langs(int n) {
    strcpy(extra, "\n[name]\n");
    for (int i = 0; i < n; i++) {
        char l[32];
        snprintf(l, sizeof l, "a%c-AA = \"x\"\n", 'a' + i);
        strcat(extra, l);
    }
    return with(extra);
}

int main() {
    // validos
    good("name-um-idioma", with("\n[name]\npt-BR = \"Calculadora\"\n"));
    {
        ParseError e;
        run(with("\n[name]\nen-US = \"Calculator\"\npt-BR = \"Calculadora\"\n"), &e);
        check("name-campos", m.name_count == 2 && strcmp(m.names[0].lang, "en-US") == 0 &&
                                 strcmp(m.names[0].name, "Calculator") == 0 &&
                                 strcmp(m.names[1].lang, "pt-BR") == 0 &&
                                 strcmp(m.names[1].name, "Calculadora") == 0);
    }
    good("name-igual-ao-padrao", with("\n[name]\nen-US = \"Calculator\"\n"));
    good("name-32-acentos", name_with("\xC3\xA9", 32));
    good("name-16-idiomas", langs(16));
    {
        ParseError e;
        run(with("x"), &e);  // so para limpar; o teste real e o abaixo
        run(kBase, &e);
        check("sem-secao-zera-idiomas", m.name_count == 0);
    }

    // erros dentro de [name] (cabecalho na linha 14, primeira entrada na 15)
    bad("name-ordem-errada", with("\n[name]\npt-BR = \"a\"\nen-US = \"b\"\n"),
        ErrorCode::KeyOutOfOrder, 16);
    bad("name-repetido", with("\n[name]\nen-US = \"a\"\nen-US = \"b\"\n"),
        ErrorCode::DuplicateKey, 16);
    bad("lang-curta", with("\n[name]\npt = \"a\"\n"), ErrorCode::BadLanguage, 15);
    bad("lang-minuscula", with("\n[name]\npt-br = \"a\"\n"), ErrorCode::BadLanguage, 15);
    bad("lang-maiuscula", with("\n[name]\nPT-BR = \"a\"\n"), ErrorCode::BadLanguage, 15);
    bad("lang-longa", with("\n[name]\nzh-Hans-CN = \"a\"\n"), ErrorCode::BadLanguage, 15);
    bad("lang-underscore", with("\n[name]\npt_BR = \"a\"\n"), ErrorCode::BadLanguage, 15);
    bad("17-idiomas", langs(17), ErrorCode::TooManyItems, 31);
    bad("valor-espaco-duplo", with("\n[name]\npt-BR = \"a  b\"\n"), ErrorCode::BadName, 15);
    bad("valor-sem-aspas", with("\n[name]\npt-BR = x\n"), ErrorCode::BadName, 15);
    bad("valor-vazio", with("\n[name]\npt-BR = \"\"\n"), ErrorCode::BadName, 15);
    bad("valor-33", name_with("a", 33), ErrorCode::ValueTooLong, 15);
    bad("sem-espacos", with("\n[name]\npt-BR=\"a\"\n"), ErrorCode::BadSyntax, 15);
    bad("espaco-duplo-apos-igual", with("\n[name]\npt-BR =  \"a\"\n"), ErrorCode::BadWhitespace, 15);

    // secoes
    bad("secao-vazia-fim", with("\n[name]\n"), ErrorCode::BadSyntax, 14);
    bad("secao-vazia-meio", with("\n[name]\n\n[permission]\nnetwork\n"), ErrorCode::BadSyntax, 14);
    bad("secao-desconhecida", with("\n[foo]\nx = 1\n"), ErrorCode::BadSyntax, 14);
    bad("acao-desconhecida", with("\n[action.foo]\n"), ErrorCode::UnknownAction, 14);
    bad("name-duas-vezes",
        with("\n[name]\npt-BR = \"a\"\n\n[name]\nen-US = \"b\"\n"),
        ErrorCode::SectionOutOfOrder, 17);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
