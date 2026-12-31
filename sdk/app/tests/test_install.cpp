// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "build.h"
#include "install.h"
#include "registry.h"
#include "remove.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include "tmpdir.h"
}

static int failures = 0;
static char base[64], root[128];
static int pkgn = 0;
static uint8_t secA[64], pubA[32], secB[64], pubB[32];
static char hexA[65], hexB[65];
static InstallResult R;
static ScanResult SR;

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static void hex(const uint8_t* p, char* out) {
    static const char d[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) { out[2 * i] = d[p[i] >> 4]; out[2 * i + 1] = d[p[i] & 15]; }
    out[64] = 0;
}

static void wr(const char* path, const void* d, size_t n, mode_t mode) {
    const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        const ssize_t w = write(fd, d, n);
        (void)w;
        close(fd);
    }
    chmod(path, mode);
}

static bool make_pkg(const char* version, const uint8_t* sec, uint32_t seed, char* out) {
    char src[160], p[200], man[800];
    snprintf(src, sizeof src, "%s/src%d", base, ++pkgn);
    mkdir(src, 0755);
    snprintf(p, sizeof p, "%s/bin", src);
    mkdir(p, 0755);
    snprintf(man, sizeof man,
             "format = 1\nid = \"br.exemplo.app\"\nname = \"Calculator\"\nversion = \"%s\"\n"
             "architecture = \"aarch64\"\ntype = \"app\"\napi_min = 1\napi_target = 1\n"
             "category = \"tools\"\nexecutable = \"bin/calc\"\nlicense = \"MIT\"\n", version);
    snprintf(p, sizeof p, "%s/manifest", src);
    wr(p, man, strlen(man), 0644);
    char elf[64];
    snprintf(elf, sizeof elf, "ELF-%s", version);
    snprintf(p, sizeof p, "%s/bin/calc", src);
    wr(p, elf, strlen(elf), 0755);
    static uint8_t data[100000];
    uint32_t s = seed;
    for (size_t i = 0; i < sizeof data; i++) { s = s * 1664525u + 1013904223u; data[i] = uint8_t(s >> 24); }
    snprintf(p, sizeof p, "%s/data.bin", src);
    wr(p, data, sizeof data, 0644);
    if (!scan_dir(src, &SR)) { scan_free(&SR); return false; }
    snprintf(out, 160, "%s/p%d.app", base, pkgn);
    const int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    BuildError be;
    const bool ok = fd >= 0 && build_package(src, SR, sec, fd, 1, &be);
    if (fd >= 0) close(fd);
    scan_free(&SR);
    return ok;
}

static void flip(const char* path, long off_from_start, long off_from_end) {
    struct stat st;
    stat(path, &st);
    const long off = off_from_end ? long(st.st_size) - off_from_end : off_from_start;
    const int fd = open(path, O_RDWR);
    uint8_t b = 0;
    const ssize_t r = pread(fd, &b, 1, off);
    (void)r;
    b ^= 0xFF;
    const ssize_t w = pwrite(fd, &b, 1, off);
    (void)w;
    close(fd);
}

static InstallError inst(const char* pkg, bool down) {
    InstallOptions o = {};
    o.downgrade = down;
    install_file(root, pkg, o, &R);
    return R.code;
}

static char P[300];
static const char* path(const char* rel) { snprintf(P, sizeof P, "%s/%s", root, rel); return P; }
static bool exists(const char* rel) { struct stat st; return lstat(path(rel), &st) == 0; }

static bool link_is(const char* rel, const char* want) {
    char b[128];
    const ssize_t n = readlink(path(rel), b, sizeof b - 1);
    if (n < 0) return false;
    b[n] = 0;
    return strcmp(b, want) == 0;
}

static bool file_is(const char* rel, const char* want) {
    char b[128] = {0};
    const int fd = open(path(rel), O_RDONLY);
    if (fd < 0) return false;
    const ssize_t n = read(fd, b, sizeof b - 1);
    close(fd);
    return n >= 0 && strcmp(b, want) == 0;
}

// Bytes do manifesto dentro do pacote: tamanho em 32 (u32), bytes a partir de 64.
static size_t pkg_manifest(const char* pkgfile, uint8_t* out, size_t cap) {
    const int fd = open(pkgfile, O_RDONLY);
    if (fd < 0) return 0;
    uint8_t sz[4];
    size_t n = 0;
    if (pread(fd, sz, 4, 32) == 4) {
        const size_t want = sz[0] | (sz[1] << 8) | (sz[2] << 16) | (size_t(sz[3]) << 24);
        if (want <= cap && pread(fd, out, want, 64) == ssize_t(want)) n = want;
    }
    close(fd);
    return n;
}

// O manifesto guardado em data/system/manifests/<id> e o do pacote, byte a byte.
static bool man_is(const char* id, const char* pkgfile) {
    static uint8_t want[kRegManifestMax + 1], got[kRegManifestMax + 1];
    size_t gn = 0;
    const size_t wn = pkg_manifest(pkgfile, want, kRegManifestMax);
    return wn > 0 && reg_read_manifest(root, id, got, sizeof got, &gn) == RegError::Ok && gn == wn &&
           memcmp(got, want, wn) == 0;
}

static int count_entries(const char* rel) {
    DIR* d = opendir(path(rel));
    if (!d) return -1;
    int n = 0;
    while (struct dirent* e = readdir(d))
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(d);
    return n;
}

static int count_entries_in(const char* rt, const char* rel) {
    char p[400];
    snprintf(p, sizeof p, "%s/%s", rt, rel);
    DIR* d = opendir(p);
    if (!d) return -1;
    int n = 0;
    while (struct dirent* e = readdir(d))
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(d);
    return n;
}

int main() {
    tmp_template(base, sizeof base, "instXXXXXX");
    if (!mkdtemp(base)) { printf("mkdtemp falhou\n"); return 1; }
    snprintf(root, sizeof root, "%s/root", base);
    mkdir(root, 0755);

    uint8_t seed[32];
    for (int i = 0; i < 32; i++) seed[i] = uint8_t(i + 1);
    crypto_ed25519_key_pair(secA, pubA, seed);
    for (int i = 0; i < 32; i++) seed[i] = uint8_t(i + 77);
    crypto_ed25519_key_pair(secB, pubB, seed);
    hex(pubA, hexA);
    hex(pubB, hexB);

    char t1[160], t2[160], a10[160], a11[160], b11[160];
    check("monta-pacotes", make_pkg("0.9.0", secA, 11, t1) && make_pkg("0.9.1", secA, 12, t2) &&
                               make_pkg("1.0.0", secA, 13, a10) && make_pkg("1.1.0", secA, 14, a11) &&
                               make_pkg("1.1.0", secB, 15, b11));

    // pacotes adulterados: nada fica para tras e nenhum uid e gasto
    flip(t1, 0, 200);   // dados do ultimo chunk
    check("dado-adulterado", inst(t1, false) == InstallError::ExtractFailed);
    check("dado-adulterado-limpo", !exists("apps/br.exemplo.app") && count_entries("data/system/staging") == 0 &&
                                       !exists("data/system/next-uid") &&
                                       [&] { AppRecord tmp; return reg_read_app(root, "br.exemplo.app", &tmp) == RegError::NotFound; }());
    flip(t2, 70, 0);    // manifesto
    check("manifesto-adulterado", inst(t2, false) == InstallError::BadPackage);
    check("manifesto-adulterado-limpo", !exists("apps/br.exemplo.app") && !exists("data/system/next-uid"));
    check("falhas-nao-deixam-manifesto", count_entries("data/system/manifests") == 0);

    // um id do sistema nao se instala por cima
    {
        char sys[300];
        snprintf(sys, sizeof sys, "%s/system", root);
        mkdir(sys, 0755);
        AppRecord rec;
        memset(&rec, 0, sizeof rec);
        rec.uid = 10001;
        rec.version[0] = 1;
        memcpy(rec.key_hex, hexA, 65);
        rec.state = AppState::Installed;
        check("monta-app-do-sistema", reg_init(sys) == RegError::Ok && reg_write_app(sys, "br.exemplo.app", rec) == RegError::Ok);
        check("sistema-recusado", inst(a10, false) == InstallError::SystemApp && !exists("apps/br.exemplo.app") &&
                                      !exists("data/system/next-uid"));
        rec.state = AppState::Removed;
        check("tira-app-do-sistema", reg_write_app(sys, "br.exemplo.app", rec) == RegError::Ok);
    }
    // na imagem, apps e um link para data/apps: instalar e limpar tem de atravessar o link
    rmdir(path("apps"));
    mkdir(path("data"), 0755);
    check("apps-como-link", mkdir(path("data/apps"), 0755) == 0 && symlink("data/apps", path("apps")) == 0);

    // primeira instalacao
    check("primeira", inst(a10, false) == InstallError::Ok && R.uid == kFirstUserUid && !R.updated);
    check("arquivos", file_is("apps/br.exemplo.app/1.0.0/bin/calc", "ELF-1.0.0"));
    {
        struct stat st;
        check("modo-executavel", stat(path("apps/br.exemplo.app/1.0.0/bin/calc"), &st) == 0 &&
                                     (st.st_mode & 07777) == 0755);
        check("modo-dados", stat(path("apps/br.exemplo.app/1.0.0/data.bin"), &st) == 0 &&
                                (st.st_mode & 07777) == 0644 && st.st_size == 100000);
        check("diretorio-0755", stat(path("apps/br.exemplo.app/1.0.0/bin"), &st) == 0 &&
                                    (st.st_mode & 07777) == 0755);
    }
    check("current", link_is("apps/br.exemplo.app/current", "1.0.0"));
    {
        AppRecord rec;
        check("registro", reg_read_app(root, "br.exemplo.app", &rec) == RegError::Ok && rec.uid == kFirstUserUid &&
                              rec.version[0] == 1 && rec.version[1] == 0 && rec.version[2] == 0 &&
                              strcmp(rec.key_hex, hexA) == 0 && rec.state == AppState::Installed);
    }
    check("next-uid", file_is("data/system/next-uid", "11001\n"));
    check("staging-vazio", count_entries("data/system/staging") == 0);
    check("manifest-nao-vira-arquivo", !exists("apps/br.exemplo.app/1.0.0/manifest"));
    check("manifesto-guardado", man_is("br.exemplo.app", a10) && count_entries("data/system/manifests") == 1);
    {
        static uint8_t got[kRegManifestMax + 1];
        size_t gn = 0;
        Manifest m;
        ParseError pe;
        struct stat st;
        check("manifesto-guardado-le-de-volta",
              reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &gn) == RegError::Ok &&
                  parse_manifest(got, gn, &m, &pe) && strcmp(m.id, "br.exemplo.app") == 0 &&
                  strcmp(m.executable, "bin/calc") == 0 && m.version[0] == 1 && m.version[1] == 0);
        check("manifesto-guardado-modo-0644", stat(path("data/system/manifests/br.exemplo.app"), &st) == 0 &&
                                                  S_ISREG(st.st_mode) && (st.st_mode & 07777) == 0644);
    }

    // mesma versao, chave diferente
    check("mesma-versao", inst(a10, false) == InstallError::AlreadyInstalled);
    check("mesma-versao-com-downgrade", inst(a10, true) == InstallError::AlreadyInstalled);
    check("chave-diferente", inst(b11, false) == InstallError::KeyMismatch);
    check("chave-diferente-com-downgrade", inst(b11, true) == InstallError::KeyMismatch);
    check("nada-mudou", link_is("apps/br.exemplo.app/current", "1.0.0") && !exists("apps/br.exemplo.app/1.1.0") &&
                            file_is("data/system/next-uid", "11001\n") && count_entries("data/system/staging") == 0);
    check("recusas-nao-mexem-no-manifesto", man_is("br.exemplo.app", a10) && count_entries("data/system/manifests") == 1);

    // atualizacao
    check("atualiza", inst(a11, false) == InstallError::Ok && R.uid == kFirstUserUid && R.updated);
    check("atualiza-arquivos", file_is("apps/br.exemplo.app/1.1.0/bin/calc", "ELF-1.1.0") &&
                                   !exists("apps/br.exemplo.app/1.0.0") &&
                                   link_is("apps/br.exemplo.app/current", "1.1.0"));
    check("atualiza-uid-igual", file_is("data/system/next-uid", "11001\n"));
    {
        AppRecord rec;
        check("atualiza-registro", reg_read_app(root, "br.exemplo.app", &rec) == RegError::Ok &&
                                       rec.uid == kFirstUserUid && rec.version[1] == 1);
    }
    check("atualiza-manifesto", man_is("br.exemplo.app", a11) && !man_is("br.exemplo.app", a10));

    // downgrade
    check("downgrade-sem-opcao", inst(a10, false) == InstallError::DowngradeNeedsFlag);
    wr(path("data/system/pin"), "x", 1, 0600);
    check("pin-definido", pin_is_set(root));
    check("downgrade-com-pin", inst(a10, true) == InstallError::PinBlocked);
    {
        AppRecord rec;
        check("downgrade-com-pin-nao-mudou", reg_read_app(root, "br.exemplo.app", &rec) == RegError::Ok &&
                                                 rec.version[1] == 1 && exists("apps/br.exemplo.app/1.1.0") &&
                                                 count_entries("data/system/staging") == 0);
    }
    unlink(path("data/system/pin"));
    check("sem-pin", !pin_is_set(root));
    check("downgrade", inst(a10, true) == InstallError::Ok && R.uid == kFirstUserUid && R.updated);
    check("downgrade-arquivos", file_is("apps/br.exemplo.app/1.0.0/bin/calc", "ELF-1.0.0") &&
                                    !exists("apps/br.exemplo.app/1.1.0") &&
                                    link_is("apps/br.exemplo.app/current", "1.0.0"));
    check("downgrade-manifesto", man_is("br.exemplo.app", a10));

    // sobras: staging, versao sem registro, current errado, app sem registro
    mkdir(path("data/system/staging/lixo"), 0755);
    wr(path("data/system/staging/lixo/x"), "x", 1, 0644);
    mkdir(path("apps/br.exemplo.app/9.9.9"), 0755);
    unlink(path("apps/br.exemplo.app/current"));
    const int sl = symlink("9.9.9", path("apps/br.exemplo.app/current"));
    (void)sl;
    mkdir(path("apps/br.outro.app"), 0755);
    mkdir(path("apps/br.outro.app/1.0.0"), 0755);
    check("limpeza", install_cleanup(root));
    check("limpeza-staging", count_entries("data/system/staging") == 0);
    check("limpeza-versao-sobrando", !exists("apps/br.exemplo.app/9.9.9"));
    check("limpeza-current", link_is("apps/br.exemplo.app/current", "1.0.0"));
    check("limpeza-app-sem-registro", !exists("apps/br.outro.app"));
    check("limpeza-mantem-registrada", file_is("apps/br.exemplo.app/1.0.0/bin/calc", "ELF-1.0.0"));
    // queda entre registro e current: current ausente
    unlink(path("apps/br.exemplo.app/current"));
    check("limpeza-current-ausente", install_cleanup(root) && link_is("apps/br.exemplo.app/current", "1.0.0"));

    // trava
    {
        int fd = -1;
        check("pega-trava", reg_lock(root, &fd) == RegError::Ok);
        check("ocupado", inst(a11, false) == InstallError::Busy);
        check("cleanup-ocupado", !install_cleanup(root));
        reg_unlock(fd);
        check("trava-solta", inst(a11, false) == InstallError::Ok);
    }

    // falha ao gravar: o app e o manifesto ficam como estavam. O temporario do
    // registro vira diretorio, entao o open da gravacao falha (ate para root).
    {
        char tm[300], tp[300];
        snprintf(tm, sizeof tm, "%s/data/system/manifests/.tmp-%d", root, int(getpid()));
        snprintf(tp, sizeof tp, "%s/data/system/packages/.tmp-%d", root, int(getpid()));
        check("antes-das-falhas", man_is("br.exemplo.app", a11) && link_is("apps/br.exemplo.app/current", "1.1.0"));
        mkdir(tm, 0755);
        check("falha-no-manifesto", inst(a10, true) == InstallError::RegistryFailed);
        check("falha-no-manifesto-nada-mudou", man_is("br.exemplo.app", a11) && !exists("apps/br.exemplo.app/1.0.0") &&
                                                   link_is("apps/br.exemplo.app/current", "1.1.0") &&
                                                   count_entries("data/system/staging") == 0);
        rmdir(tm);
        mkdir(tp, 0755);
        check("falha-no-registro", inst(a10, true) == InstallError::RegistryFailed);
        {
            AppRecord rec;
            check("falha-no-registro-manifesto-antigo-volta",
                  man_is("br.exemplo.app", a11) && !exists("apps/br.exemplo.app/1.0.0") &&
                      link_is("apps/br.exemplo.app/current", "1.1.0") &&
                      reg_read_app(root, "br.exemplo.app", &rec) == RegError::Ok && rec.version[1] == 1 &&
                      count_entries("data/system/manifests") == 1);
        }
        rmdir(tp);
        check("sem-falha-instala", inst(a10, true) == InstallError::Ok && man_is("br.exemplo.app", a10));

        // instalacao nova com falha no registro: nada fica, nem o manifesto
        char root4[160], tp4[300];
        snprintf(root4, sizeof root4, "%s/root4", base);
        mkdir(root4, 0755);
        reg_init(root4);
        snprintf(tp4, sizeof tp4, "%s/data/system/packages/.tmp-%d", root4, int(getpid()));
        mkdir(tp4, 0755);
        InstallOptions o = {};
        o.downgrade = false;
        check("nova-falha-no-registro", !install_file(root4, a10, o, &R) && R.code == InstallError::RegistryFailed);
        {
            char mp[300], ap[300];
            snprintf(mp, sizeof mp, "%s/data/system/manifests/br.exemplo.app", root4);
            snprintf(ap, sizeof ap, "%s/apps/br.exemplo.app", root4);
            struct stat st;
            check("nova-falha-nao-deixa-manifesto-nem-app", stat(mp, &st) != 0 && stat(ap, &st) != 0);
        }
        rmdir(tp4);
        // o uid da tentativa que falhou ja foi gasto e nunca e reutilizado
        check("nova-sem-falha-instala", install_file(root4, a10, o, &R) && R.uid == kFirstUserUid + 1);
    }

    // limpeza de manifestos: sem registro ou `removed` apaga; corrompido e nome
    // estranho ficam (na duvida, nao apaga)
    {
        wr(path("data/system/manifests/br.orfao.app"), "x", 1, 0644);
        wr(path("data/system/manifests/.tmp-1234"), "x", 1, 0644);
        wr(path("data/system/manifests/LIXO"), "x", 1, 0644);
        wr(path("data/system/packages/br.corrompido.app"), "lixo\n", 5, 0644);
        wr(path("data/system/manifests/br.corrompido.app"), "x", 1, 0644);
        AppRecord rr;
        memset(&rr, 0, sizeof rr);
        rr.uid = 10500;
        rr.version[0] = 1;
        memcpy(rr.key_hex, hexA, 65);
        rr.state = AppState::Removed;
        check("prepara-removido-com-manifesto", reg_write_app(root, "br.removido.app", rr) == RegError::Ok);
        wr(path("data/system/manifests/br.removido.app"), "x", 1, 0644);
        check("limpeza-manifestos", install_cleanup(root));
        check("limpeza-manifesto-sem-registro", !exists("data/system/manifests/br.orfao.app"));
        check("limpeza-manifesto-temporario", !exists("data/system/manifests/.tmp-1234"));
        check("limpeza-manifesto-removido", !exists("data/system/manifests/br.removido.app") &&
                                                exists("data/system/packages/br.removido.app"));
        check("limpeza-manifesto-corrompido-fica", exists("data/system/manifests/br.corrompido.app"));
        check("limpeza-manifesto-nome-estranho-fica", exists("data/system/manifests/LIXO"));
        check("limpeza-manifesto-instalado-fica", man_is("br.exemplo.app", a10));
        unlink(path("data/system/manifests/br.corrompido.app"));
        unlink(path("data/system/packages/br.corrompido.app"));
        unlink(path("data/system/manifests/LIXO"));
        unlink(path("data/system/packages/br.removido.app"));
    }

    // remove: o manifesto sai junto, com e sem --manter-dados
    {
        RemoveResult rm;
        check("remove-manter-dados", remove_app(root, "br.exemplo.app", true, &rm));
        AppRecord rec;
        check("remove-manter-dados-apaga-manifesto", !exists("data/system/manifests/br.exemplo.app") &&
                                                         reg_read_app(root, "br.exemplo.app", &rec) == RegError::Ok &&
                                                         rec.state == AppState::Removed);
        check("reinstala-grava-manifesto", inst(a10, false) == InstallError::Ok && man_is("br.exemplo.app", a10));
        check("remove-tudo", remove_app(root, "br.exemplo.app", false, &rm));
        check("remove-tudo-apaga-manifesto", !exists("data/system/manifests/br.exemplo.app") &&
                                                 count_entries("data/system/manifests") == 0 &&
                                                 reg_read_app(root, "br.exemplo.app", &rec) == RegError::NotFound);
    }

    // app removido (dados mantidos): mesma chave devolve o mesmo uid
    {
        char root2[160];
        snprintf(root2, sizeof root2, "%s/root2", base);
        mkdir(root2, 0755);
        reg_init(root2);
        AppRecord rec;
        memset(&rec, 0, sizeof rec);
        rec.uid = 10007;
        rec.version[0] = 1;
        memcpy(rec.key_hex, hexA, 65);
        rec.state = AppState::Removed;
        check("prepara-removido", reg_write_app(root2, "br.exemplo.app", rec) == RegError::Ok);
        char np[200];
        snprintf(np, sizeof np, "%s/data/system/next-uid", root2);
        wr(np, "10010\n", 6, 0644);
        InstallOptions o = {};
        o.downgrade = false;
        check("removido-chave-diferente", !install_file(root2, b11, o, &R) && R.code == InstallError::KeyMismatch);
        check("removido-mesma-chave", install_file(root2, a10, o, &R) && R.uid == 10007 && !R.updated);
        check("removido-next-uid-intacto", [&] {
            char b[16] = {0};
            const int fd = open(np, O_RDONLY);
            const ssize_t n = read(fd, b, sizeof b - 1);
            close(fd);
            return n >= 0 && strcmp(b, "10010\n") == 0;
        }());
        check("removido-estado", reg_read_app(root2, "br.exemplo.app", &rec) == RegError::Ok &&
                                     rec.state == AppState::Installed && rec.uid == 10007);
    }

    // uids esgotados
    {
        char root3[160], np[200];
        snprintf(root3, sizeof root3, "%s/root3", base);
        mkdir(root3, 0755);
        reg_init(root3);
        snprintf(np, sizeof np, "%s/data/system/next-uid", root3);
        wr(np, "20000\n", 6, 0644);
        InstallOptions o = {};
        o.downgrade = false;
        check("uids-esgotados", !install_file(root3, a10, o, &R) && R.code == InstallError::NoUids);
        char sd[200], ap[200];
        snprintf(sd, sizeof sd, "%s/data/system/staging", root3);
        snprintf(ap, sizeof ap, "%s/apps/br.exemplo.app", root3);
        struct stat st;
        check("uids-esgotados-limpo", stat(ap, &st) != 0);
    }

    // decodificador de fora (o installd usa um que fala com o filho sem privilegio) e gancho da pasta de dados
    {
        struct Dec {
            int fd;
            int calls;
            int mode;  // 0 certo, 1 bytes errados com Ok, 2 recusa, 3 bytes certos mas um bit trocado
        } dec{-1, 0, 0};
        auto decode = [](void* c, uint64_t off, uint32_t csz, uint32_t sz, uint8_t* out) -> PkgError {
            Dec* d = static_cast<Dec*>(c);
            d->calls++;
            if (d->mode == 2) return PkgError::ChunkDecompressFailed;
            uint8_t comp[kChunkSize + 1024];
            if (csz > sizeof comp || pread(d->fd, comp, csz, off_t(off)) != ssize_t(csz)) return PkgError::ReadFailed;
            if (d->mode == 1) {
                memset(out, 0x41, sz);
                return PkgError::Ok;
            }
            const PkgError e = decode_frame(comp, csz, sz, out);
            if (e == PkgError::Ok && d->mode == 3) out[0] ^= 1;
            return e;
        };
        FrameDecoder fdec{decode, &dec};
        struct Hook {
            int calls;
            uint32_t uid;
            char id[64];
            bool ok;
        } hook{0, 0, "", true};
        auto prep = [](void* c, const char* rt, const char* id, uint32_t uid) {
            Hook* h = static_cast<Hook*>(c);
            h->calls++;
            h->uid = uid;
            snprintf(h->id, sizeof h->id, "%s", id);
            char d[300];
            snprintf(d, sizeof d, "%s/data/%s", rt, id);
            mkdir(d, 0700);  // o installd faz isto e o chown
            return h->ok;
        };
        dec.fd = open(a10, O_RDONLY);
        InstallOptions o = {};
        o.decoder = &fdec;
        o.prepare_data = prep;
        o.prepare_ctx = &hook;
        char rt[160];
        auto fresh = [&](const char* name) {
            snprintf(rt, sizeof rt, "%s/%s", base, name);
            mkdir(rt, 0755);
            reg_init(rt);
        };
        AppRecord rec;

        fresh("rootd1");
        dec.mode = 1;
        check("decodificador-bytes-errados-recusado", !install_file(rt, a10, o, &R) && R.code == InstallError::ExtractFailed &&
                                                          R.pkg.code == PkgError::ChunkHashMismatch);
        check("decodificador-errado-nao-instala", reg_read_app(rt, "br.exemplo.app", &rec) == RegError::NotFound && hook.calls == 0);
        dec.mode = 3;
        check("decodificador-bit-trocado-recusado", !install_file(rt, a10, o, &R) && R.pkg.code == PkgError::ChunkHashMismatch);
        dec.mode = 2;
        check("decodificador-recusa", !install_file(rt, a10, o, &R) && R.code == InstallError::ExtractFailed &&
                                          R.pkg.code == PkgError::ChunkDecompressFailed);
        check("falhas-deixam-staging-vazio", count_entries_in(rt, "data/system/staging") == 0);

        dec.mode = 0;
        dec.calls = 0;
        check("decodificador-certo-instala", install_file(rt, a10, o, &R) && R.code == InstallError::Ok && dec.calls > 0);
        check("gancho-chamado-uma-vez-com-uid-e-id", hook.calls == 1 && hook.uid == R.uid && strcmp(hook.id, "br.exemplo.app") == 0);
        check("pasta-de-dados-criada-antes-do-registro", reg_read_app(rt, "br.exemplo.app", &rec) == RegError::Ok && rec.uid == hook.uid);

        fresh("rootd2");
        hook.calls = 0;
        hook.ok = false;
        check("gancho-falha-desfaz", !install_file(rt, a10, o, &R) && R.code == InstallError::Io && hook.calls == 1 &&
                                         reg_read_app(rt, "br.exemplo.app", &rec) == RegError::NotFound &&
                                         count_entries_in(rt, "data/system/staging") == 0 &&
                                         count_entries_in(rt, "data/system/manifests") == 0);
        close(dec.fd);
    }

    // arquivo que nao e pacote
    check("nao-e-pacote", inst(path("data/system/next-uid"), false) == InstallError::BadPackage);
    check("pacote-inexistente", inst("/tmp/nao-existe-xyz.app", false) == InstallError::Io);

    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s", base);
    const int rc = system(cmd);
    (void)rc;

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
