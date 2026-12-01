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

static char buf[4096];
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

int main() {
    ParseError e;

    good("uma-permissao", with("\n[permission]\nnetwork\n"));
    run(with("\n[permission]\nnetwork\nfiles.images\n"), &e);
    check("bits-duas", m.permissions == (PermNetwork | PermFilesImages));
    run(with("\n[permission]\nnetwork\nfiles.images\nfiles.videos\nfiles.audio\n"
             "files.documents\nfiles.downloads\nnotifications\nbackground.audio\n"
             "background.transfer\nfiles.all\ninstall\n"), &e);
    check("bits-todas-11", m.permissions == 0x7FF);
    run(with("\n[permission]\nbackground.audio\nbackground.transfer\n"), &e);
    check("bits-background-audio-e-transfer",
          m.permissions == (PermBackgroundAudio | PermBackgroundTransfer));
    run(with("\n[permission]\ninstall\n"), &e);
    check("bits-so-install", m.permissions == PermInstall);
    run(kBase, &e);
    check("sem-secao-zero-permissoes", m.permissions == 0);

    good("name-e-permission",
         with("\n[name]\npt-BR = \"Calculadora\"\n\n[permission]\nnetwork\n"));
    run(with("\n[name]\npt-BR = \"Calculadora\"\n\n[permission]\nnetwork\n"), &e);
    check("name-e-permission-campos",
          m.name_count == 1 && m.permissions == PermNetwork);

    // erros (cabecalho na linha 14, primeira entrada na 15)
    bad("desconhecida", with("\n[permission]\nfoo\n"), ErrorCode::UnknownPermission, 15);
    bad("maiuscula", with("\n[permission]\nNetwork\n"), ErrorCode::UnknownPermission, 15);
    bad("com-igual", with("\n[permission]\nnetwork = true\n"), ErrorCode::UnknownPermission, 15);
    bad("repetida", with("\n[permission]\nnetwork\nnetwork\n"), ErrorCode::DuplicatePermission, 16);
    bad("fora-de-ordem", with("\n[permission]\nfiles.images\nnetwork\n"),
        ErrorCode::PermissionOutOfOrder, 16);
    bad("especial-antes-de-normal", with("\n[permission]\nfiles.all\nbackground.audio\n"),
        ErrorCode::PermissionOutOfOrder, 16);
    bad("background-sozinho-nao-existe-mais", with("\n[permission]\nbackground\n"),
        ErrorCode::UnknownPermission, 15);
    bad("background-tipo-desconhecido", with("\n[permission]\nbackground.location\n"),
        ErrorCode::UnknownPermission, 15);
    bad("transfer-antes-de-audio", with("\n[permission]\nbackground.transfer\nbackground.audio\n"),
        ErrorCode::PermissionOutOfOrder, 16);
    bad("background-audio-repetida", with("\n[permission]\nbackground.audio\nbackground.audio\n"),
        ErrorCode::DuplicatePermission, 16);
    bad("vazia-fim", with("\n[permission]\n"), ErrorCode::BadSyntax, 14);
    bad("vazia-meio", with("\n[permission]\n\n[action.open]\n"), ErrorCode::BadSyntax, 14);
    bad("permission-antes-de-name",
        with("\n[permission]\nnetwork\n\n[name]\npt-BR = \"a\"\n"),
        ErrorCode::SectionOutOfOrder, 17);
    bad("permission-duas-vezes",
        with("\n[permission]\nnetwork\n\n[permission]\ninstall\n"),
        ErrorCode::SectionOutOfOrder, 17);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
