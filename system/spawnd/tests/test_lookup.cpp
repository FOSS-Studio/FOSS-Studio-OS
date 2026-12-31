// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// lookup_app / launch_for_uid (lookup.h). A raiz de teste e montada com as funcoes
// de gravacao do proprio instalador (sdk/app/lib), entao este teste tambem confere
// que quem escreve e quem le concordam no formato.
#include "lookup.h"

#include "manifest.h"  // sdk/app/lib
#include "registry.h"  // sdk/app/lib

#include <dirent.h>
#include <fcntl.h>
#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static int nfd() {
    DIR* d = opendir("/proc/self/fd");
    int n = 0;
    while (d && readdir(d)) n++;
    if (d) closedir(d);
    return n;
}

static int rm_cb(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }
static void rm_rf(const char* p) { (void)nftw(p, rm_cb, 16, FTW_DEPTH | FTW_PHYS); }

// Raiz nova (pasta temporaria com reg_init feito). Devolve false se nao der.
static bool new_root(char* out, size_t cap) {
    const char* base = getenv("TMPDIR");
    snprintf(out, cap, "%s/spawnd-lookup-XXXXXX", base && *base ? base : "/tmp");
    if (!mkdtemp(out)) return false;
    return reg_init(out) == RegError::Ok;
}

static void put(const char* root, const char* rel, const void* data, size_t n) {
    char p[600];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return;
    const ssize_t w = write(fd, data, n);
    (void)w;
    close(fd);
}
static void put_str(const char* root, const char* rel, const char* s) { put(root, rel, s, strlen(s)); }

static const char* kKey = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";

enum Man { kManOk = 0, kManMissing, kManGarbage, kManOtherId, kManBadExe, kManCount };

// Grava registro e manifesto como o instalador grava.
static bool add_app(const char* root, const char* id, uint32_t uid, AppState st, int man,
                    const char* exe = "bin/calc") {
    AppRecord rec;
    memset(&rec, 0, sizeof rec);
    rec.uid = uid;
    rec.version[0] = 1;
    memcpy(rec.key_hex, kKey, 65);
    rec.state = st;
    if (reg_write_app(root, id, rec) != RegError::Ok) return false;
    if (man == kManMissing) return true;
    char text[600];
    if (man == kManGarbage) {
        snprintf(text, sizeof text, "isto nao e um manifesto\n");
    } else {
        snprintf(text, sizeof text,
                 "format = 1\nid = \"%s\"\nname = \"Calculator\"\nversion = \"1.0.0\"\narchitecture = \"aarch64\"\n"
                 "type = \"app\"\napi_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"%s\"\nlicense = \"MIT\"\n",
                 man == kManOtherId ? "br.outro.app" : id, man == kManBadExe ? "../x" : exe);
    }
    return reg_write_manifest(root, id, (const uint8_t*)text, strlen(text)) == RegError::Ok;
}

static bool is(const char* root, uint32_t uid, LookupError want, const char* id = nullptr, const char* exe = nullptr) {
    AppInfo a;
    memset(&a, 0xAB, sizeof a);
    const LookupError e = lookup_app(root, uid, &a);
    if (e != want) return false;
    if (want == LookupError::Ok) return strcmp(a.id, id) == 0 && strcmp(a.executable, exe) == 0;
    for (size_t i = 0; i < sizeof a; i++)
        if (((const char*)&a)[i] != 0) return false;  // erro: tudo zerado
    return true;
}

static bool zeroed(const LaunchPlan& p) {
    for (size_t i = 0; i < sizeof p; i++)
        if (((const char*)&p)[i]) return false;
    return true;
}

// Apps do sistema: registro em <raiz>/system, codigo em <raiz>/system/apps, dados em <raiz>/data.
static void test_system_apps() {
    char r[256];
    if (!new_root(r, sizeof r)) { check("raiz-temporaria-sistema", false); return; }
    char s[300];
    snprintf(s, sizeof s, "%s/system", r);
    mkdir(s, 0755);
    check("monta-sistema", reg_init(s) == RegError::Ok &&
                               add_app(s, "br.foss.launcher", 10001, AppState::Installed, kManOk) &&
                               add_app(r, "br.exemplo.meu", 11000, AppState::Installed, kManOk));
    AppInfo a;
    check("sistema-marcado", lookup_app(r, 10001, &a) == LookupError::Ok && a.system);
    check("da-pessoa-nao-marcado", lookup_app(r, 11000, &a) == LookupError::Ok && !a.system);
    LaunchPlan p;
    char want[600];
    snprintf(want, sizeof want, "%s/system/apps/br.foss.launcher", r);
    check("plano-sistema-codigo", launch_for_uid(r, "/sys/fs/cgroup/fso", 10001, 1ull << 31, &p) == LaunchForUid::Ok &&
                                      strcmp(p.app_dir, want) == 0);
    snprintf(want, sizeof want, "%s/data/br.foss.launcher", r);
    check("plano-sistema-dados-na-raiz", strcmp(p.home, want) == 0);
    uint32_t u = 0;
    char name[200];
    check("lista-sistema-primeiro", lookup_next_app(r, 0, &u, name, sizeof name) && u == 10001);
    check("lista-depois-a-pessoa", lookup_next_app(r, 10001, &u, name, sizeof name) && u == 11000);
    check("lista-acaba", !lookup_next_app(r, 11000, &u, name, sizeof name));
    rm_rf(r);
}

static void test_basic() {
    char r[256];
    if (!new_root(r, sizeof r)) { check("raiz-temporaria", false); return; }
    check("tres-apps", add_app(r, "br.exemplo.calc", 10000, AppState::Installed, kManOk) &&
                           add_app(r, "br.exemplo.notas", 10001, AppState::Installed, kManOk, "bin/notas") &&
                           add_app(r, "br.exemplo.fim", 19999, AppState::Installed, kManOk, "app/principal"));
    check("acha-o-primeiro", is(r, 10000, LookupError::Ok, "br.exemplo.calc", "bin/calc"));
    check("acha-o-segundo", is(r, 10001, LookupError::Ok, "br.exemplo.notas", "bin/notas"));
    check("acha-o-ultimo-uid", is(r, 19999, LookupError::Ok, "br.exemplo.fim", "app/principal"));
    check("uid-sem-app", is(r, 10002, LookupError::NotFound));
    check("uid-fora-da-faixa", is(r, 9999, LookupError::NotFound) && is(r, 20000, LookupError::NotFound) &&
                                   is(r, 0, LookupError::NotFound) && is(r, 0xFFFFFFFFu, LookupError::NotFound));

    LaunchPlan p;
    check("plano-pronto", launch_for_uid(r, "/sys/fs/cgroup/fso", 10001, uint64_t(4096) << 20, &p) == LaunchForUid::Ok &&
                              p.uid == 10001 && p.gid == 10001 &&
                              strstr(p.exec_path, "/apps/br.exemplo.notas/current/bin/notas") != nullptr &&
                              strncmp(p.exec_path, r, strlen(r)) == 0 &&
                              strcmp(p.cgroup, "/sys/fs/cgroup/fso/app-10001") == 0 &&
                              strstr(p.home, "/data/br.exemplo.notas") != nullptr);
    check("plano-uid-fora-da-faixa", launch_for_uid(r, "/c", 9999, uint64_t(4096) << 20, &p) == LaunchForUid::BadUid && zeroed(p) &&
                                         launch_for_uid(r, "/c", 20000, uint64_t(4096) << 20, &p) == LaunchForUid::BadUid && zeroed(p));
    (void)launch_for_uid(r, "/sys/fs/cgroup/fso", 10001, uint64_t(4096) << 20, &p);  // p cheio
    check("plano-nao-instalado", launch_for_uid(r, "/c", 10002, uint64_t(4096) << 20, &p) == LaunchForUid::NotInstalled && zeroed(p));
    check("plano-base-cgroup-ruim", launch_for_uid(r, "rel", 10000, uint64_t(4096) << 20, &p) == LaunchForUid::PlanRefused);
    check("plano-memtotal-pequeno", launch_for_uid(r, "/c", 10000, uint64_t(1) << 20, &p) == LaunchForUid::PlanRefused);
    check("plano-recusado-zera", zeroed(p));
    rm_rf(r);
}

static void test_states() {
    char r[256];
    if (!new_root(r, sizeof r)) { check("raiz-temporaria-2", false); return; }
    (void)add_app(r, "br.exemplo.calc", 10000, AppState::Removed, kManOk);
    check("removido-nao-conta", is(r, 10000, LookupError::NotFound));
    (void)add_app(r, "br.exemplo.calc", 10000, AppState::Installed, kManOk);
    check("reinstalado-conta", is(r, 10000, LookupError::Ok, "br.exemplo.calc", "bin/calc"));
    // dois com o mesmo uid, um removido: vale o instalado
    (void)add_app(r, "br.exemplo.velho", 10000, AppState::Removed, kManOk);
    check("removido-e-instalado-mesmo-uid", is(r, 10000, LookupError::Ok, "br.exemplo.calc", "bin/calc"));
    // dois instalados com o mesmo uid: corrompido, nunca escolhe um
    (void)add_app(r, "br.exemplo.outro", 10000, AppState::Installed, kManOk);
    check("dois-instalados-mesmo-uid-corrompido", is(r, 10000, LookupError::Corrupt));
    rm_rf(r);
}

static void test_manifest_faults() {
    char r[256];
    if (!new_root(r, sizeof r)) { check("raiz-temporaria-3", false); return; }
    (void)add_app(r, "br.t.sem", 10000, AppState::Installed, kManMissing);
    (void)add_app(r, "br.t.lixo", 10001, AppState::Installed, kManGarbage);
    (void)add_app(r, "br.t.troca", 10002, AppState::Installed, kManOtherId);
    (void)add_app(r, "br.t.exe", 10003, AppState::Installed, kManBadExe);
    (void)add_app(r, "br.t.bom", 10004, AppState::Installed, kManOk);
    check("sem-manifesto-corrompido", is(r, 10000, LookupError::Corrupt));
    check("manifesto-lixo-corrompido", is(r, 10001, LookupError::Corrupt));
    check("manifesto-de-outro-id-corrompido", is(r, 10002, LookupError::Corrupt));
    check("executable-invalido-corrompido", is(r, 10003, LookupError::Corrupt));
    check("os-defeitos-nao-contaminam-o-bom", is(r, 10004, LookupError::Ok, "br.t.bom", "bin/calc"));
    // manifesto grande demais e vazio escritos a mao
    static uint8_t big[kRegManifestMax + 10];
    memset(big, 'x', sizeof big);
    put(r, "data/system/manifests/br.t.bom", big, sizeof big);
    check("manifesto-grande-demais-corrompido", is(r, 10004, LookupError::Corrupt));
    put(r, "data/system/manifests/br.t.bom", "", 0);
    check("manifesto-vazio-corrompido", is(r, 10004, LookupError::Corrupt));
    {
        char p[400];
        snprintf(p, sizeof p, "%s/data/system/manifests/br.t.bom", r);
        unlink(p);
        mkdir(p, 0755);
        check("manifesto-diretorio-corrompido", is(r, 10004, LookupError::Corrupt));
        rmdir(p);
    }
    LaunchPlan lp;
    lp.uid = 7;
    check("plano-corrompido", launch_for_uid(r, "/c", 10000, uint64_t(4096) << 20, &lp) == LaunchForUid::Corrupt && zeroed(lp));
    rm_rf(r);
}

static void test_junk() {
    char r[256];
    if (!new_root(r, sizeof r)) { check("raiz-temporaria-4", false); return; }
    (void)add_app(r, "br.t.bom", 10000, AppState::Installed, kManOk);
    put_str(r, "data/system/packages/.tmp-1234", "x");
    put_str(r, "data/system/packages/LIXO", "x");
    put_str(r, "data/system/packages/br.", "x");
    check("lixo-na-pasta-e-ignorado", is(r, 10000, LookupError::Ok, "br.t.bom", "bin/calc"));
    check("nome-que-nao-e-id-nao-vira-corrupcao", is(r, 10001, LookupError::NotFound));
    // pasta ou link com nome de id valido: anomalia, conta como registro corrompido
    {
        char p[400];
        snprintf(p, sizeof p, "%s/data/system/packages/br.pasta.app", r);
        mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/data/system/packages/br.link.app", r);
        const int sl = symlink("br.t.bom", p);
        (void)sl;
    }
    check("pasta-e-link-alheios-sao-ignorados-se-o-app-existe", is(r, 10000, LookupError::Ok, "br.t.bom", "bin/calc"));
    check("pasta-e-link-sem-achar-e-corrupt", is(r, 10001, LookupError::Corrupt));
    {
        char p[400];
        snprintf(p, sizeof p, "%s/data/system/packages/br.pasta.app", r);
        rmdir(p);
        snprintf(p, sizeof p, "%s/data/system/packages/br.link.app", r);
        unlink(p);
    }
    check("tirada-a-anomalia-volta-a-nao-instalado", is(r, 10001, LookupError::NotFound));
    // registro corrompido de outro app: ignorado se o app procurado existe...
    put_str(r, "data/system/packages/br.t.quebrado", "lixo\n");
    check("registro-corrompido-alheio-e-ignorado", is(r, 10000, LookupError::Ok, "br.t.bom", "bin/calc"));
    // ...mas quem nao e achado passa a ser corrompido, nao "nao instalado"
    check("sem-achar-com-registro-corrompido-e-corrupt", is(r, 10001, LookupError::Corrupt));
    {
        LaunchPlan p;
        check("plano-corrompido-vira-3", launch_for_uid(r, "/c", 10001, uint64_t(4096) << 20, &p) == LaunchForUid::Corrupt);
    }
    // limite de entradas: com 20 apps e limite 5, recusa em vez de adivinhar
    char r2[256];
    if (new_root(r2, sizeof r2)) {
        for (int i = 0; i < 20; i++) {
            char id[40];
            snprintf(id, sizeof id, "br.t.a%d", i);
            (void)add_app(r2, id, 10000 + uint32_t(i), AppState::Installed, kManOk);
        }
        AppInfo a;
        check("sem-limite-acha", lookup_app(r2, 10019, &a, 100) == LookupError::Ok);
        check("entradas-demais-corrompido", lookup_app(r2, 10019, &a, 5) == LookupError::Corrupt);
        check("limite-igual-ao-numero-de-entradas", lookup_app(r2, 10019, &a, 20) == LookupError::Ok);
        check("limite-uma-a-menos", lookup_app(r2, 10019, &a, 19) == LookupError::Corrupt);
        rm_rf(r2);
    }
    rm_rf(r);
}

static bool next_is(const char* root, uint32_t after, uint32_t want_uid, const char* want_name) {
    uint32_t u = 77;
    char n[kMaxName + 1];
    memset(n, 'x', sizeof n);
    const bool ok = lookup_next_app(root, after, &u, n, sizeof n);
    if (want_uid == 0) return !ok && u == 0 && n[0] == 0;
    return ok && u == want_uid && strcmp(n, want_name) == 0;
}

static void test_next() {
    char r[256];
    if (!new_root(r, sizeof r)) { check("next-raiz-temporaria", false); return; }
    // gravados fora de ordem de uid e de nome: a ordem do resultado e a do uid
    check("next-monta", add_app(r, "br.exemplo.zeta", 10005, AppState::Installed, kManOk) &&
                            add_app(r, "br.exemplo.alfa", 10009, AppState::Installed, kManOk) &&
                            add_app(r, "br.exemplo.meio", 10001, AppState::Installed, kManOk));
    check("next-do-comeco", next_is(r, 0, 10001, "Calculator"));
    check("next-depois-do-primeiro", next_is(r, 10001, 10005, "Calculator"));
    check("next-pula-uid-sem-app", next_is(r, 10005, 10009, "Calculator"));
    check("next-depois-do-ultimo-acaba", next_is(r, 10009, 0, ""));
    check("next-after-no-meio-de-um-buraco", next_is(r, 10002, 10005, "Calculator"));
    check("next-after-enorme-acaba", next_is(r, 0xFFFFFFFFu, 0, ""));
    check("next-removido-nao-aparece", add_app(r, "br.exemplo.velho", 10002, AppState::Removed, kManOk) && next_is(r, 10001, 10005, "Calculator"));
    check("next-sem-manifesto-pula", add_app(r, "br.exemplo.sem", 10003, AppState::Installed, kManMissing) && next_is(r, 10001, 10005, "Calculator"));
    check("next-manifesto-torto-pula", add_app(r, "br.exemplo.torto", 10004, AppState::Installed, kManGarbage) && next_is(r, 10001, 10005, "Calculator"));
    check("next-manifesto-de-outro-id-pula", add_app(r, "br.exemplo.outro", 10006, AppState::Installed, kManOtherId) && next_is(r, 10005, 10009, "Calculator"));
    // dois registros instalados com o mesmo uid: nenhum dos dois aparece (abrir tambem falharia)
    check("next-uid-repetido-pula", add_app(r, "br.exemplo.gemeo1", 10007, AppState::Installed, kManOk) &&
                                        add_app(r, "br.exemplo.gemeo2", 10007, AppState::Installed, kManOk) && next_is(r, 10005, 10009, "Calculator"));
    check("next-lixo-na-pasta-ignorado", (put_str(r, "data/system/packages/.tmp-1", "lixo"), next_is(r, 10005, 10009, "Calculator")));
    uint32_t u;
    char small[kMaxName];
    check("next-buffer-pequeno-recusado", !lookup_next_app(r, 0, &u, small, sizeof small) && u == 0);
    char n[kMaxName + 1];
    check("next-raiz-ruim", !lookup_next_app("rel", 0, &u, n, sizeof n) && !lookup_next_app(nullptr, 0, &u, n, sizeof n) && !lookup_next_app("", 0, &u, n, sizeof n));
    check("next-limite-de-entradas", !lookup_next_app(r, 0, &u, n, sizeof n, 3));
    const int fds = nfd();
    for (int i = 0; i < 50; i++) (void)lookup_next_app(r, 0, &u, n, sizeof n);
    check("next-nao-vaza-descritor", nfd() == fds);
    // nome com acento e o maior nome (128 bytes) cabem
    {
        char big[900], name[kMaxName + 1];
        for (int i = 0; i < 32; i++) memcpy(name + 4 * i, "\xF0\x9F\x98\x80", 4);  // 32 caracteres de 4 bytes
        name[128] = 0;
        AppRecord rec;
        memset(&rec, 0, sizeof rec);
        rec.uid = 10100; rec.version[0] = 1; memcpy(rec.key_hex, kKey, 65); rec.state = AppState::Installed;
        reg_write_app(r, "br.exemplo.grande", rec);
        snprintf(big, sizeof big,
                 "format = 1\nid = \"br.exemplo.grande\"\nname = \"%s\"\nversion = \"1.0.0\"\narchitecture = \"aarch64\"\n"
                 "type = \"app\"\napi_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"bin/g\"\nlicense = \"MIT\"\n", name);
        reg_write_manifest(r, "br.exemplo.grande", (const uint8_t*)big, strlen(big));
        check("next-nome-no-limite", next_is(r, 10009, 10100, name));
    }
    rm_rf(r);
    check("next-sem-raiz", next_is(r, 0, 0, ""));
}

static void test_root() {
    AppInfo a;
    LaunchPlan p;
    check("root-nulo", lookup_app(nullptr, 10000, &a) == LookupError::BadRoot);
    check("root-vazio", lookup_app("", 10000, &a) == LookupError::BadRoot);
    check("root-relativo", lookup_app("rel/ativo", 10000, &a) == LookupError::BadRoot);
    check("root-barra-no-fim", lookup_app("/tmp/", 10000, &a) == LookupError::BadRoot);
    check("root-com-ponto-ponto", lookup_app("/tmp/../etc", 10000, &a) == LookupError::BadRoot);
    check("root-barra-dupla", lookup_app("/tmp//x", 10000, &a) == LookupError::BadRoot);
    check("root-inexistente", lookup_app("/nao/existe/mesmo", 10000, &a) == LookupError::NotFound);
    check("plano-root-ruim", launch_for_uid("rel", "/c", 10000, uint64_t(4096) << 20, &p) == LaunchForUid::PlanRefused);
    char r[256];
    if (new_root(r, sizeof r)) {
        char pk[400];
        snprintf(pk, sizeof pk, "%s/data/system/packages", r);
        rmdir(pk);
        check("sem-pasta-de-registros", lookup_app(r, 10000, &a) == LookupError::NotFound);
        put_str(r, "data/system/packages", "sou um arquivo");
        check("pasta-de-registros-e-arquivo-io", lookup_app(r, 10000, &a) == LookupError::IoError);
        LaunchPlan lp;
        check("plano-io", launch_for_uid(r, "/c", 10000, uint64_t(4096) << 20, &lp) == LaunchForUid::IoError);
        rm_rf(r);
    }
}

static void test_many() {
    char r[256];
    if (!new_root(r, sizeof r)) { check("raiz-temporaria-5", false); return; }
    bool ok = true;
    for (int i = 0; i < 300; i++) {
        char id[40], exe[40];
        snprintf(id, sizeof id, "br.m.a%d", i);
        snprintf(exe, sizeof exe, "bin/x%d", i);
        ok = ok && add_app(r, id, 10000 + uint32_t(i), AppState::Installed, kManOk, exe);
    }
    check("monta-300", ok);
    bool all = true;
    for (int i = 0; i < 300; i++) {
        char id[40], exe[40];
        snprintf(id, sizeof id, "br.m.a%d", i);
        snprintf(exe, sizeof exe, "bin/x%d", i);
        all = all && is(r, 10000 + uint32_t(i), LookupError::Ok, id, exe);
    }
    check("acha-os-300", all);
    check("301o-nao-existe", is(r, 10300, LookupError::NotFound));
    const int before = nfd();
    for (int i = 0; i < 100; i++) {
        AppInfo a;
        (void)lookup_app(r, 10000 + uint32_t(i % 400), &a);
        (void)lookup_app("/nao/existe", 10000, &a);
        (void)lookup_app("rel", 10000, &a);
    }
    check("sem-vazamento-de-descritor", nfd() == before);
    rm_rf(r);
}

// Modelo: raizes aleatorias com defeitos misturados contra a regra escrita a mao.
static void test_model() {
    int bad = 0, rounds = 0, oks = 0, corrupts = 0, notfound = 0;
    for (int round = 0; round < 150; round++) {
        char r[256];
        if (!new_root(r, sizeof r)) { bad++; break; }
        struct A { uint32_t uid; bool installed; int man; };
        A apps[10];
        const int n = 2 + int(rnd() % 9);
        bool corrupt_rec = false;
        for (int i = 0; i < n; i++) {
            char id[40];
            snprintf(id, sizeof id, "br.t.a%d", i);
            apps[i].uid = 10000 + uint32_t(rnd() % 6);  // poucos uids: repete de proposito
            apps[i].installed = rnd() % 4 != 0;
            apps[i].man = rnd() % 3 ? int(kManOk) : int(rnd() % kManCount);
            if (!add_app(r, id, apps[i].uid, apps[i].installed ? AppState::Installed : AppState::Removed, apps[i].man))
                bad++;
        }
        if (rnd() % 4 == 0) { put_str(r, "data/system/packages/br.t.quebrado", "lixo\n"); corrupt_rec = true; }
        if (rnd() % 3 == 0) put_str(r, "data/system/packages/.tmp-9", "x");
        for (uint32_t u = 10000; u < 10008; u++) {
            int cands = 0, which = -1;
            for (int i = 0; i < n; i++)
                if (apps[i].installed && apps[i].uid == u) { cands++; which = i; }
            LookupError want;
            if (cands > 1) want = LookupError::Corrupt;
            else if (cands == 1) want = apps[which].man == kManOk ? LookupError::Ok : LookupError::Corrupt;
            else want = corrupt_rec ? LookupError::Corrupt : LookupError::NotFound;
            AppInfo a;
            const LookupError got = lookup_app(r, u, &a);
            bool good = got == want;
            if (good && want == LookupError::Ok) {
                char id[40];
                snprintf(id, sizeof id, "br.t.a%d", which);
                good = strcmp(a.id, id) == 0 && strcmp(a.executable, "bin/calc") == 0;
            }
            if (!good) bad++;
            if (want == LookupError::Ok) oks++;
            else if (want == LookupError::Corrupt) corrupts++;
            else notfound++;
            rounds++;
        }
        rm_rf(r);
    }
    check("modelo-1200-consultas", bad == 0 && rounds == 1200);
    check("modelo-viu-os-tres-resultados", oks > 100 && corrupts > 100 && notfound > 50);
}

int main() {
    test_basic();
    test_system_apps();
    test_states();
    test_manifest_faults();
    test_junk();
    test_root();
    test_next();
    test_many();
    test_model();
    printf("%s\n", failures ? "FALHOU" : "tudo certo");
    return failures ? 1 : 0;
}
