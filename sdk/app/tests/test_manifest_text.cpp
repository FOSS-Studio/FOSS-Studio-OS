// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "manifest_text.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void expect(const char* name, const char* text, size_t size, bool ok,
                   ErrorCode code, uint32_t line) {
    ParseError e;
    memset(&e, 0, sizeof e);
    bool got = check_manifest_text((const uint8_t*)text, size, &e);
    bool good = (got == ok) && (ok || (e.code == code && e.line == line));
    if (good) {
        printf("ok %s\n", name);
    } else {
        printf("FALHOU %s: ok=%d codigo=%d linha=%u (%s)\n", name, got,
               int(e.code), e.line, e.detail);
        failures++;
    }
}

#define OK(n, t) expect(n, t, strlen(t), true, ErrorCode::Ok, 0)
#define BAD(n, t, c, l) expect(n, t, strlen(t), false, ErrorCode::c, l)

int main() {
    OK("minimo", "a\n");
    OK("com-secao", "format = 1\nid = \"a\"\n\n[name]\npt-BR = \"x\"\n");
    OK("utf8-valido", "caf\xC3\xA9\n");
    OK("utf8-4-bytes", "x\xF0\x9F\x98\x80\n");

    expect("vazio", "", 0, false, ErrorCode::BadLineEnding, 0);
    BAD("sem-lf-final", "a", BadLineEnding, 1);
    BAD("cr", "a\r\n", BadLineEnding, 1);
    BAD("tab", "a\n\tb\n", BadWhitespace, 2);
    BAD("controle", "a\x01\n", BadEncoding, 1);
    BAD("del", "a\x7f\n", BadEncoding, 1);
    expect("nul", "a\0b\n", 4, false, ErrorCode::BadEncoding, 1);
    BAD("c1", "\xC2\x85\n", BadEncoding, 1);
    BAD("sobrelongo", "a\xC0\x80\n", BadEncoding, 1);
    BAD("substituto", "\xED\xA0\x80\n", BadEncoding, 1);
    BAD("truncado", "\xE2\x82\n", BadEncoding, 1);
    BAD("acima-10ffff", "\xF4\x90\x80\x80\n", BadEncoding, 1);
    BAD("byte-ff", "a\nb\n\xFF\n", BadEncoding, 3);

    BAD("espaco-fim", "a \n", BadWhitespace, 1);
    BAD("espaco-comeco", " a\n", BadWhitespace, 1);
    BAD("branco-primeiro", "\na\n", BadWhitespace, 1);
    BAD("branco-ultimo", "a\n\n", BadWhitespace, 2);
    BAD("branco-duplo", "a\n\n\n[x]\n", BadWhitespace, 2);
    BAD("branco-sem-secao", "a\n\nb\n", BadWhitespace, 2);
    BAD("secao-sem-branco", "a\n[x]\n", BadWhitespace, 2);

    // Limite de tamanho: 16384 passa, 16385 nao.
    static char big[kMaxManifestBytes + 1];
    memset(big, 'a', sizeof big);
    big[kMaxManifestBytes - 1] = '\n';
    expect("16384-bytes", big, kMaxManifestBytes, true, ErrorCode::Ok, 0);
    big[kMaxManifestBytes - 1] = 'a';
    big[kMaxManifestBytes] = '\n';
    expect("16385-bytes", big, kMaxManifestBytes + 1, false, ErrorCode::TooLarge, 0);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
