// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "manifest.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static Manifest m;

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

// "\n[action.open]\ntypes = " + lista + "\n"
static char tbuf[4096];
static const char* open_types(const char* list) {
    strcpy(tbuf, "\n[action.open]\ntypes = ");
    strcat(tbuf, list);
    strcat(tbuf, "\n");
    return with(tbuf);
}

static const char* many(int n, int wide) {
    strcpy(tbuf, "\n[action.open]\ntypes = [");
    for (int i = 0; i < n; i++) {
        char it[16];
        snprintf(it, sizeof it, "%s\"a/%c%c\"", i ? ", " : "", 'a' + i / 26, 'a' + i % 26);
        strcat(tbuf, it);
    }
    (void)wide;
    strcat(tbuf, "]\n");
    return with(tbuf);
}

static const char* long_type(int bs) {
    strcpy(tbuf, "\n[action.open]\ntypes = [\"a/");
    for (int i = 0; i < bs; i++) strcat(tbuf, "b");
    strcat(tbuf, "\"]\n");
    return with(tbuf);
}

int main() {
    ParseError e;

    // validos
    good("home", with("\n[action.home]\n"));
    run(with("\n[action.home]\n"), &e);
    check("home-campos", m.actions[0].present && m.actions[0].type_count == 0 &&
                             !m.actions[1].present && !m.actions[2].present);
    good("open-um-tipo", open_types("[\"image/png\"]"));
    run(open_types("[\"image/png\"]"), &e);
    check("open-campos", m.actions[1].present && m.actions[1].type_count == 1 &&
                             strcmp(m.actions[1].types[0], "image/png") == 0);
    good("open-curinga-e-tipo", open_types("[\"audio/*\", \"image/png\"]"));
    run(open_types("[\"audio/*\", \"image/png\"]"), &e);
    check("open-dois-campos", m.actions[1].type_count == 2 &&
                                  strcmp(m.actions[1].types[0], "audio/*") == 0 &&
                                  strcmp(m.actions[1].types[1], "image/png") == 0);
    good("curinga-e-outro-grupo", open_types("[\"image-x/png\", \"image/*\"]"));
    good("tres-acoes",
         with("\n[action.home]\n\n[action.open]\ntypes = [\"image/*\"]\n\n"
              "[action.send]\ntypes = [\"text/plain\"]\n"));
    good("tudo",
         with("\n[name]\npt-BR = \"Calculadora\"\n\n[permission]\nnetwork\n\n"
              "[action.home]\n\n[action.open]\ntypes = [\"image/png\"]\n"));
    good("32-tipos", many(32, 0));
    good("tipo-64-bytes", long_type(62));
    run(kBase, &e);
    check("sem-acoes", !m.actions[0].present && !m.actions[1].present && !m.actions[2].present);

    // home (cabecalho na 14, primeira linha de dentro na 15)
    bad("home-com-linha", with("\n[action.home]\ntypes = [\"a/b\"]\n"), ErrorCode::BadSyntax, 15);
    bad("home-com-types-vazio", with("\n[action.home]\ntypes = []\n"), ErrorCode::BadSyntax, 15);
    bad("home-depois-de-open",
        with("\n[action.open]\ntypes = [\"image/png\"]\n\n[action.home]\n"),
        ErrorCode::SectionOutOfOrder, 17);

    // estrutura de open/send
    bad("open-vazio-fim", with("\n[action.open]\n"), ErrorCode::BadSyntax, 14);
    bad("open-vazio-meio", with("\n[action.open]\n\n[action.send]\ntypes = [\"a/b\"]\n"),
        ErrorCode::BadSyntax, 14);
    bad("open-chave-errada", with("\n[action.open]\nfoo = 1\n"), ErrorCode::BadSyntax, 15);
    bad("open-sem-espaco", with("\n[action.open]\ntypes=[\"a/b\"]\n"), ErrorCode::BadSyntax, 15);
    bad("open-espaco-duplo", with("\n[action.open]\ntypes =  [\"a/b\"]\n"),
        ErrorCode::BadWhitespace, 15);
    bad("open-linha-extra", with("\n[action.open]\ntypes = [\"a/b\"]\nfoo = 1\n"),
        ErrorCode::BadSyntax, 16);
    bad("send-depois-de-open-invertido",
        with("\n[action.send]\ntypes = [\"a/b\"]\n\n[action.open]\ntypes = [\"a/b\"]\n"),
        ErrorCode::SectionOutOfOrder, 17);
    bad("open-duas-vezes",
        with("\n[action.open]\ntypes = [\"a/b\"]\n\n[action.open]\ntypes = [\"a/c\"]\n"),
        ErrorCode::SectionOutOfOrder, 17);
    bad("action-antes-de-permission",
        with("\n[action.home]\n\n[permission]\nnetwork\n"), ErrorCode::SectionOutOfOrder, 16);

    // formato da lista
    bad("lista-vazia", open_types("[]"), ErrorCode::BadMime, 15);
    bad("nao-e-lista", open_types("\"image/png\""), ErrorCode::BadSyntax, 15);
    bad("item-sem-aspas", open_types("[image/png]"), ErrorCode::BadSyntax, 15);
    bad("sem-espaco-entre-itens", open_types("[\"a/b\",\"c/d\"]"), ErrorCode::BadSyntax, 15);
    bad("virgula-no-fim", open_types("[\"a/b\", ]"), ErrorCode::BadSyntax, 15);
    bad("aspas-sem-fim", open_types("[\"a/b]"), ErrorCode::BadSyntax, 15);

    // tipos MIME
    bad("mime-maiuscula", open_types("[\"Image/png\"]"), ErrorCode::BadMime, 15);
    bad("mime-sem-barra", open_types("[\"image\"]"), ErrorCode::BadMime, 15);
    bad("mime-duas-barras", open_types("[\"a/b/c\"]"), ErrorCode::BadMime, 15);
    bad("mime-curinga-total", open_types("[\"*/*\"]"), ErrorCode::BadMime, 15);
    bad("mime-curinga-comeco", open_types("[\"*/png\"]"), ErrorCode::BadMime, 15);
    bad("mime-curinga-parcial", open_types("[\"image/p*\"]"), ErrorCode::BadMime, 15);
    bad("mime-parametro", open_types("[\"text/plain; charset=utf-8\"]"), ErrorCode::BadMime, 15);
    bad("mime-barra-no-fim", open_types("[\"image/\"]"), ErrorCode::BadMime, 15);
    bad("mime-vazio", open_types("[\"\"]"), ErrorCode::BadMime, 15);

    // ordem, repeticao, redundancia
    bad("fora-de-ordem", open_types("[\"image/png\", \"audio/*\"]"), ErrorCode::MimeNotSorted, 15);
    bad("repetido", open_types("[\"image/png\", \"image/png\"]"), ErrorCode::MimeNotSorted, 15);
    bad("redundante", open_types("[\"image/*\", \"image/png\"]"), ErrorCode::MimeRedundant, 15);
    bad("curinga-depois-do-tipo", open_types("[\"image/png\", \"image/*\"]"),
        ErrorCode::MimeNotSorted, 15);

    // limites
    bad("33-tipos", many(33, 0), ErrorCode::TooManyItems, 15);
    bad("tipo-65-bytes", long_type(63), ErrorCode::ValueTooLong, 15);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
