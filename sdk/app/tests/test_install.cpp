// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "build.h"
#include "install.h"
#include "registry.h"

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
    InstallOptions o;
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

static int count_entries(const char* rel) {
    DIR* d = opendir(path(rel));
    if (!d) return -1;
    int n = 0;
    while (struct dirent* e = readdir(d))
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
    closedir(d);
    return n;
}

int main() {
    strcpy(base, "/tmp/instXXXXXX");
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
                                       reg_read_app(root, "br.exemplo.app", (AppRecord[1]){}) == RegError::NotFound);
    flip(t2, 70, 0);    // manifesto
    check("manifesto-adulterado", inst(t2, false) == InstallError::BadPackage);
    check("manifesto-adulterado-limpo", !exists("apps/br.exemplo.app") && !exists("data/system/next-uid"));

    // primeira instalacao
    check("primeira", inst(a10, false) == InstallError::Ok && R.uid == 10000 && !R.updated);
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
        check("registro", reg_read_app(root, "br.exemplo.app", &rec) == RegError::Ok && rec.uid == 10000 &&
                              rec.version[0] == 1 && rec.version[1] == 0 && rec.version[2] == 0 &&
                              strcmp(rec.key_hex, hexA) == 0 && rec.state == AppState::Installed);
    }
    check("next-uid", file_is("data/system/next-uid", "10001\n"));
    check("staging-vazio", count_entries("data/system/staging") == 0);
    check("manifest-nao-vira-arquivo", !exists("apps/br.exemplo.app/1.0.0/manifest"));

    // mesma versao, chave diferente
    check("mesma-versao", inst(a10, false) == InstallError::AlreadyInstalled);
    check("mesma-versao-com-downgrade", inst(a10, true) == InstallError::AlreadyInstalled);
    check("chave-diferente", inst(b11, false) == InstallError::KeyMismatch);
    check("chave-diferente-com-downgrade", inst(b11, true) == InstallError::KeyMismatch);
    check("nada-mudou", link_is("apps/br.exemplo.app/current", "1.0.0") && !exists("apps/br.exemplo.app/1.1.0") &&
                            file_is("data/system/next-uid", "10001\n") && count_entries("data/system/staging") == 0);

    // atualizacao
    check("atualiza", inst(a11, false) == InstallError::Ok && R.uid == 10000 && R.updated);
    check("atualiza-arquivos", file_is("apps/br.exemplo.app/1.1.0/bin/calc", "ELF-1.1.0") &&
                                   !exists("apps/br.exemplo.app/1.0.0") &&
                                   link_is("apps/br.exemplo.app/current", "1.1.0"));
    check("atualiza-uid-igual", file_is("data/system/next-uid", "10001\n"));
    {
        AppRecord rec;
        check("atualiza-registro", reg_read_app(root, "br.exemplo.app", &rec) == RegError::Ok &&
                                       rec.uid == 10000 && rec.version[1] == 1);
    }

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
    check("downgrade", inst(a10, true) == InstallError::Ok && R.uid == 10000 && R.updated);
    check("downgrade-arquivos", file_is("apps/br.exemplo.app/1.0.0/bin/calc", "ELF-1.0.0") &&
                                    !exists("apps/br.exemplo.app/1.1.0") &&
                                    link_is("apps/br.exemplo.app/current", "1.0.0"));

    // sobras: staging, versao sem registro, current errado, app sem registro
    mkdir(path("data/system/staging/lixo"), 0755);
    wr(path("data/system/staging/lixo/x"), "x", 1, 0644);
    mkdir(path("apps/br.exemplo.app/9.9.9"), 0755);
    unlink(path("apps/br.exemplo.app/current"));
    symlink("9.9.9", path("apps/br.exemplo.app/current"));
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
        InstallOptions o;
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
        InstallOptions o;
        o.downgrade = false;
        check("uids-esgotados", !install_file(root3, a10, o, &R) && R.code == InstallError::NoUids);
        char sd[200], ap[200];
        snprintf(sd, sizeof sd, "%s/data/system/staging", root3);
        snprintf(ap, sizeof ap, "%s/apps/br.exemplo.app", root3);
        struct stat st;
        check("uids-esgotados-limpo", stat(ap, &st) != 0);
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
