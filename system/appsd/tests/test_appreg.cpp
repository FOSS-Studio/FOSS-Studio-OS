// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// appreg.h: uid -> instalado? + tipos de segundo plano declarados no manifesto.
#include "appreg.h"

#include "fixture.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static bool got(const char* r, uint32_t uid, uint8_t want) {
    AppMeta m;
    memset(&m, 0xAB, sizeof m);
    return registry_app_lookup(r, uid, &m) && m.bg_declared == want;
}
static bool none(const char* r, uint32_t uid) {
    AppMeta m;
    memset(&m, 0xAB, sizeof m);
    return !registry_app_lookup(r, uid, &m) && m.bg_declared == 0;  // erro: zerado
}

int main() {
    char r[256];
    if (!fx_new_root(r, sizeof r)) { check("raiz-temporaria", false); return 1; }
    check("monta", fx_add_app(r, "br.t.semperm", 10000, "") && fx_add_app(r, "br.t.audio", 10001, "background.audio\n") &&
                       fx_add_app(r, "br.t.transfer", 10002, "background.transfer\n") &&
                       fx_add_app(r, "br.t.ambos", 10003, "background.audio\nbackground.transfer\n") &&
                       fx_add_app(r, "br.t.outra", 10004, "notifications\n"));
    check("sem-permissao-nada-declarado", got(r, 10000, 0));
    check("audio-e-o-bit-0", got(r, 10001, 1));
    check("transfer-e-o-bit-1", got(r, 10002, 2));
    check("ambos", got(r, 10003, 3));
    check("outra-permissao-nao-conta", got(r, 10004, 0));
    check("uid-sem-app", none(r, 10005));
    check("uid-de-sistema", none(r, 1000) && none(r, 0));
    check("uid-acima-da-faixa", none(r, 20000) && none(r, 0xFFFFFFFFu));
    check("raiz-ruim", none("relativo", 10000));
    check("removido-nao-abre", fx_add_removed(r, "br.t.velho", 10006) && none(r, 10006));
    check("manifesto-quebrado-nao-abre", fx_break_manifest(r, "br.t.audio") && none(r, 10001));
    check("quebrado-nao-contamina-os-outros", got(r, 10003, 3));
    fx_rm_rf(r);
    check("sem-raiz", none(r, 10000));
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
