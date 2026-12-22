// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "msg.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static InstMsg blank() {
    InstMsg m;
    memset(&m, 0, sizeof m);
    return m;
}
static bool enc(const InstMsg& m, InstDir d, uint8_t* b, size_t* n) { return inst_encode(m, d, b, kInstMaxSize, n); }
static InstDecodeError dec(const uint8_t* b, size_t n, uint32_t fds, InstDir d, InstMsg* m) { return inst_decode(b, n, fds, d, m); }

int main() {
    uint8_t b[kInstMaxSize];
    size_t n = 0;
    InstMsg m, o;

    m = blank();
    m.type = kInstInstall;
    m.flags = kInstFlagDowngrade;
    check("install-codifica", enc(m, InstDir::ToServer, b, &n) && n == kInstHeader + 4);
    check("install-ida-e-volta", dec(b, n, 1, InstDir::ToServer, &o) == InstDecodeError::Ok && o.type == kInstInstall && o.flags == kInstFlagDowngrade);
    check("install-sem-fd", dec(b, n, 0, InstDir::ToServer, &o) == InstDecodeError::BadFds);
    check("install-dois-fds", dec(b, n, 2, InstDir::ToServer, &o) == InstDecodeError::BadFds);
    m.flags = 2;
    check("install-flag-desconhecida-nao-codifica", !enc(m, InstDir::ToServer, b, &n));
    m.flags = 0;
    enc(m, InstDir::ToServer, b, &n);
    b[8] = 2;
    check("install-flag-desconhecida-nao-decodifica", dec(b, n, 1, InstDir::ToServer, &o) == InstDecodeError::BadField);
    check("install-na-direcao-errada", dec(b, n, 1, InstDir::ToClient, &o) == InstDecodeError::UnknownType);

    m = blank();
    m.type = kInstRemove;
    snprintf(m.id, sizeof m.id, "br.exemplo.app");
    m.flags = kInstFlagKeepData;
    check("remove-codifica", enc(m, InstDir::ToServer, b, &n) && n == kInstHeader + 4 + kInstIdField);
    check("remove-ida-e-volta", dec(b, n, 0, InstDir::ToServer, &o) == InstDecodeError::Ok && strcmp(o.id, "br.exemplo.app") == 0 && o.flags == kInstFlagKeepData);
    check("remove-com-fd", dec(b, n, 1, InstDir::ToServer, &o) == InstDecodeError::BadFds);
    m.id[0] = 0;
    check("remove-id-vazio-nao-codifica", !enc(m, InstDir::ToServer, b, &n));
    snprintf(m.id, sizeof m.id, "Maiuscula");
    check("remove-id-invalido-nao-codifica", !enc(m, InstDir::ToServer, b, &n));
    snprintf(m.id, sizeof m.id, "br.exemplo.app");
    enc(m, InstDir::ToServer, b, &n);
    b[kInstHeader + 4 + 20] = 'x';  // lixo depois do zero final
    check("remove-lixo-depois-do-nome", dec(b, n, 0, InstDir::ToServer, &o) == InstDecodeError::BadField);
    enc(m, InstDir::ToServer, b, &n);
    b[kInstHeader + 4] = '\n';
    check("remove-controle-no-id", dec(b, n, 0, InstDir::ToServer, &o) == InstDecodeError::BadField);

    m = blank();
    m.type = kInstResult;
    m.code = kInstOk;
    m.uid = 10022;
    m.updated = 1;
    snprintf(m.text, sizeof m.text, "br.exemplo.app 1.0.0 instalado (acentuação ok)");
    check("result-codifica", enc(m, InstDir::ToClient, b, &n) && n == kInstHeader + 16 + kInstTextField);
    check("result-ida-e-volta", dec(b, n, 0, InstDir::ToClient, &o) == InstDecodeError::Ok && o.uid == 10022 && o.updated == 1 && strcmp(o.text, m.text) == 0);
    check("result-com-fd", dec(b, n, 1, InstDir::ToClient, &o) == InstDecodeError::BadFds);
    m.code = kInstFailed;
    m.lib = 3;
    check("result-failed-com-lib", enc(m, InstDir::ToClient, b, &n) && dec(b, n, 0, InstDir::ToClient, &o) == InstDecodeError::Ok && o.lib == 3);
    m.code = kInstOk;
    check("result-ok-com-lib-nao-codifica", !enc(m, InstDir::ToClient, b, &n));
    m.lib = 0;
    m.code = kInstCodeMax + 1;
    check("result-codigo-fora-nao-codifica", !enc(m, InstDir::ToClient, b, &n));
    m.code = kInstOk;
    m.updated = 2;
    check("result-updated-2-nao-codifica", !enc(m, InstDir::ToClient, b, &n));
    m.updated = 0;
    m.text[0] = '\n';
    check("result-controle-no-texto-nao-codifica", !enc(m, InstDir::ToClient, b, &n));
    memset(m.text, 'a', sizeof m.text);
    check("result-texto-sem-zero-nao-codifica", !enc(m, InstDir::ToClient, b, &n));
    m.text[0] = 0;
    m.id[0] = 'x';
    check("result-com-id-nao-codifica", !enc(m, InstDir::ToClient, b, &n));

    // limites gerais
    check("curta-demais", dec(b, 4, 0, InstDir::ToClient, &o) == InstDecodeError::TooShort);
    m = blank();
    m.type = kInstResult;
    snprintf(m.text, sizeof m.text, "x");
    enc(m, InstDir::ToClient, b, &n);
    check("tamanho-no-cabecalho-errado", dec(b, n - 1, 0, InstDir::ToClient, &o) == InstDecodeError::BadLength);
    b[0] = 77;
    check("tipo-desconhecido", dec(b, n, 0, InstDir::ToClient, &o) == InstDecodeError::UnknownType);
    check("encode-cap-pequeno", !inst_encode(m, InstDir::ToClient, b, 10, &n));
    m.type = 55;
    check("encode-tipo-desconhecido", !enc(m, InstDir::ToClient, b, &n));
    check("so-install-leva-fd", inst_msg_fds(kInstInstall) == 1 && inst_msg_fds(kInstRemove) == 0 && inst_msg_fds(kInstResult) == 0);

    if (failures) printf("%d teste(s) falharam\n", failures);
    else printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
