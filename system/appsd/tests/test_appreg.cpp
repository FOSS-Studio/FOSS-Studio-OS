// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// appreg.h: uid -> instalado? + tipos de segundo plano declarados no manifesto.
#include "appreg.h"

#include "fixture.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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
    // ---- quem e o launcher: arquivo data/system/home + manifesto com [action.home] ----
    check("monta-launcher", fx_add_home_app(r, "br.t.launcher", 10010) && fx_add_home_app(r, "br.t.outro", 10011) && fx_add_app(r, "br.t.comum", 10012, ""));
    check("sem-arquivo-ninguem-e-launcher", !registry_is_home(r, 10010) && !registry_is_home(r, 10011));
    check("grava-home", fx_write_home(r, "10010\n", 0644));
    check("o-escolhido-com-a-acao-e-launcher", registry_is_home(r, 10010));
    check("outro-com-a-acao-nao-e", !registry_is_home(r, 10011));
    check("app-comum-nao-e", !registry_is_home(r, 10012) && !registry_is_home(r, 10000));
    check("modo-0600-vale", fx_write_home(r, "10010\n", 0600) && registry_is_home(r, 10010));
    check("escolher-outro-troca-na-hora", fx_write_home(r, "10011\n", 0644) && registry_is_home(r, 10011) && !registry_is_home(r, 10010));
    check("escolhido-sem-a-acao-nao-vale", fx_write_home(r, "10012\n", 0644) && !registry_is_home(r, 10012));
    check("escolhido-nao-instalado-nao-vale", fx_write_home(r, "10099\n", 0644) && !registry_is_home(r, 10099));
    check("escolhido-removido-nao-vale", fx_add_removed(r, "br.t.velho2", 10013) && fx_write_home(r, "10013\n", 0644) && !registry_is_home(r, 10013));
    check("manifesto-quebrado-nao-vale", fx_write_home(r, "10010\n", 0644) && fx_break_manifest(r, "br.t.launcher") && !registry_is_home(r, 10010));
    check("monta-de-novo", fx_add_home_app(r, "br.t.launcher", 10010));
    check("de-volta-ao-normal", registry_is_home(r, 10010));
    const char* bad[] = {"", "\n", "10010", "10010\r\n", "10010\n\n", " 10010\n", "010010\n", "1001\n", "100100\n", "1001a\n", "+0010\n", "-0010\n",
                         "10010\n10011\n", "0x2712\n", "20000\n", "09999\n", "99999\n", "100100", "10010 ", "1000:\n", "1000/\n", "1002&\n"};
    for (const char* b : bad) {
        char name[64];
        snprintf(name, sizeof name, "formato-torto-recusado-%d", int(&b - bad));
        check(name, fx_write_home(r, b, 0644) && !registry_is_home(r, 10010) && !registry_is_home(r, 10011));
    }
    check("escrita-para-o-grupo-recusada", fx_write_home(r, "10010\n", 0664) && !registry_is_home(r, 10010));
    check("escrita-para-outros-recusada", fx_write_home(r, "10010\n", 0646) && !registry_is_home(r, 10010));
    {  // link simbolico e pasta no lugar do arquivo
        char p[600], t[600];
        snprintf(p, sizeof p, "%s/data/system/home", r);
        snprintf(t, sizeof t, "%s/data/system/home-real", r);
        check("link-simbolico-recusado", fx_write_home(r, "10010\n", 0644) && rename(p, t) == 0 && symlink(t, p) == 0 && !registry_is_home(r, 10010));
        unlink(p);
        check("pasta-no-lugar-recusada", mkdir(p, 0755) == 0 && !registry_is_home(r, 10010));
        rmdir(p);
        check("volta-a-valer", rename(t, p) == 0 && registry_is_home(r, 10010));
    }
    check("uid-de-sistema-ou-fora-da-faixa-nunca", !registry_is_home(r, 0) && !registry_is_home(r, 1000) && !registry_is_home(r, 9999) && !registry_is_home(r, 20000));
    check("raiz-ruim-nunca", !registry_is_home("relativo", 10010) && !registry_is_home(nullptr, 10010));
    {  // a lista de apps (registry_next_app) passa pelo mesmo registro
        uint32_t u = 0;
        char n[kBgNameField];
        check("lista-do-comeco", registry_next_app(r, 0, &u, n, sizeof n) && u == 10000 && strcmp(n, "Teste") == 0);
        check("lista-o-launcher-tem-o-nome-dele", registry_next_app(r, 10009, &u, n, sizeof n) && u == 10010 && strcmp(n, "Launcher") == 0);
        check("lista-pula-removido-e-quebrado", registry_next_app(r, 10004, &u, n, sizeof n) && u == 10010);
        check("lista-acaba", !registry_next_app(r, 10012, &u, n, sizeof n) && u == 0);
        check("lista-raiz-ruim", !registry_next_app("relativo", 0, &u, n, sizeof n));
    }
    fx_rm_rf(r);
    check("sem-raiz", none(r, 10000));
    check("sem-raiz-nem-launcher", !registry_is_home(r, 10010));
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
