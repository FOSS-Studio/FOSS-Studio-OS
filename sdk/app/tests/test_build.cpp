// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "build.h"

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
static char root[64], outp[64];
static ScanResult R;
static uint8_t g_sec[64], g_pub[32];

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static void content(uint32_t seed, uint8_t* o, size_t n) {
    uint32_t s = seed;
    for (size_t i = 0; i < n; i++) {
        s = s * 1664525u + 1013904223u;
        o[i] = (i / 4096) % 2 ? uint8_t(i % 7) : uint8_t(s >> 24);  // meio comprimivel
    }
}

static void path_of(const char* rel, char* out, size_t cap) { snprintf(out, cap, "%s/%s", root, rel); }

static void put_bytes(const char* rel, const uint8_t* d, size_t n, mode_t mode) {
    char p[512];
    path_of(rel, p, sizeof p);
    for (char* s = p + strlen(root) + 1; *s; s++) {
        if (*s == '/') { *s = 0; mkdir(p, 0755); *s = '/'; }
    }
    const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        const ssize_t w = write(fd, d, n);
        (void)w;
        close(fd);
    }
    chmod(p, mode);
}

static void put_gen(const char* rel, uint32_t seed, size_t n, mode_t mode) {
    static uint8_t buf[200000];
    content(seed, buf, n);
    put_bytes(rel, buf, n, mode);
}

static const char* kManifest =
    "format = 1\nid = \"br.exemplo.app\"\nname = \"Calculator\"\n"
    "version = \"1.0.0\"\narchitecture = \"aarch64\"\ntype = \"app\"\n"
    "api_min = 1\napi_target = 1\ncategory = \"tools\"\n"
    "executable = \"bin/calc\"\nicon = \"icon.png\"\nlicense = \"MIT\"\n";

static void fresh() {
    if (root[0]) {
        char cmd[256];
        snprintf(cmd, sizeof cmd, "rm -rf %s %s", root, outp);
        const int rc = system(cmd);
        (void)rc;
    }
    tmp_template(root, sizeof root, "buildXXXXXX");
    if (!mkdtemp(root)) { printf("mkdtemp falhou\n"); exit(1); }
    tmp_template(outp, sizeof outp, "outXXXXXX");
    const int fd = mkstemp(outp);
    if (fd < 0) { printf("mkstemp falhou\n"); exit(1); }
    close(fd);
    put_bytes("manifest", (const uint8_t*)kManifest, strlen(kManifest), 0644);
    put_gen("bin/calc", 1, 150000, 0755);  // 3 chunks
    put_gen("icon.png", 2, 100, 0644);
    put_gen("big.bin", 3, 65536, 0644);    // exatamente 1 chunk
    put_gen("data/vazio", 4, 0, 0644);
    char p[512];
    path_of("emptydir", p, sizeof p);
    mkdir(p, 0755);
}

struct Fd {
    int fd;
};

static bool fd_read(void* c, uint64_t off, void* buf, size_t n) {
    const int fd = ((Fd*)c)->fd;
    uint8_t* p = (uint8_t*)buf;
    while (n > 0) {
        const ssize_t r = pread(fd, p, n, off_t(off));
        if (r <= 0) return false;
        p += r;
        n -= size_t(r);
        off += uint64_t(r);
    }
    return true;
}

static uint8_t sink_buf[200000];
static size_t sink_n;
static bool sink(void*, const uint8_t* d, size_t n) {
    if (sink_n + n > sizeof sink_buf) return false;
    memcpy(sink_buf + sink_n, d, n);
    sink_n += n;
    return true;
}

static size_t read_disk(const char* rel, uint8_t* buf, size_t cap) {
    char p[512];
    path_of(rel, p, sizeof p);
    const int fd = open(p, O_RDONLY);
    if (fd < 0) return size_t(-1);
    const ssize_t r = read(fd, buf, cap);
    close(fd);
    return r < 0 ? size_t(-1) : size_t(r);
}

static bool do_build(BuildError* be) {
    const int fd = open(outp, O_WRONLY | O_TRUNC);
    if (fd < 0) return false;
    const bool ok = build_package(root, R, g_sec, fd, 3, be);
    fsync(fd);
    close(fd);
    return ok;
}

int main() {
    uint8_t seed[32];
    for (int i = 0; i < 32; i++) seed[i] = uint8_t(i + 9);
    crypto_ed25519_key_pair(g_sec, g_pub, seed);

    // ---- ida e volta ----
    fresh();
    check("scan-sem-problemas", scan_dir(root, &R));
    BuildError be;
    memset(&be, 0, sizeof be);
    const bool built = do_build(&be);
    if (!built) printf("   erro: %s\n", be.msg);
    check("monta", built);

    Fd f{open(outp, O_RDONLY)};
    struct stat st;
    fstat(f.fd, &st);
    Source src{fd_read, &f, uint64_t(st.st_size)};
    PackageError pe;
    memset(&pe, 0, sizeof pe);
    VerifiedPackage* vp = verify_package(src, &pe);
    if (!vp) printf("   verify: codigo=%d regiao=%d (%s)\n", int(pe.code), int(pe.region), pe.detail);
    check("verify-aceita", vp != nullptr);
    if (vp) {
        check("chave-publica", memcmp(vp->public_key(), g_pub, 32) == 0);
        check("manifesto", strcmp(vp->manifest().id, "br.exemplo.app") == 0);
        check("contagens", vp->index().file_count == R.entry_count && vp->index().chunk_count == 5);
        bool all = true;
        for (uint32_t i = 0; i < vp->index().file_count; i++) {
            const FileEntry fe = file_entry(vp->index(), i);
            const ScanEntry& se = R.entries[i];
            if (fe.name_len != strlen(se.path) || memcmp(fe.name, se.path, fe.name_len) != 0 ||
                fe.type != se.type || fe.mode != se.mode || fe.size != se.size) {
                all = false;
                continue;
            }
            if (fe.type != kTypeFile) continue;
            static uint8_t disk[200000];
            const size_t dn = read_disk(se.path, disk, sizeof disk);
            sink_n = 0;
            if (!read_file(*vp, i, sink, nullptr, &pe) || sink_n != dn || dn != se.size ||
                memcmp(sink_buf, disk, dn) != 0) {
                printf("   arquivo %s nao confere\n", se.path);
                all = false;
            }
        }
        check("todos-os-arquivos-conferem", all);
        free_verified(vp);
    }
    close(f.fd);
    scan_free(&R);

    // ---- falhas: o arquivo muda depois da varredura ----
    char p[512];
    fresh();
    scan_dir(root, &R);
    put_gen("bin/calc", 1, 140000, 0755);  // encolheu
    check("arquivo-encolheu", !do_build(&be));
    scan_free(&R);

    fresh();
    scan_dir(root, &R);
    put_gen("icon.png", 2, 101, 0644);     // cresceu
    check("arquivo-cresceu", !do_build(&be));
    scan_free(&R);

    fresh();
    scan_dir(root, &R);
    path_of("icon.png", p, sizeof p);
    unlink(p);
    if (symlink("bin/calc", p) != 0) printf("symlink falhou\n");              // virou symlink
    check("arquivo-virou-symlink", !do_build(&be));
    scan_free(&R);

    fresh();
    scan_dir(root, &R);
    path_of("big.bin", p, sizeof p);
    chmod(p, 0600);                        // modo mudou
    check("modo-mudou", !do_build(&be));
    scan_free(&R);

    fresh();
    scan_dir(root, &R);
    {
        const int fd = open(outp, O_WRONLY | O_TRUNC);
        check("nivel-0", !build_package(root, R, g_sec, fd, 0, &be));
        check("nivel-20", !build_package(root, R, g_sec, fd, 20, &be));
        close(fd);
    }
    scan_free(&R);

    char cmd[256];
    snprintf(cmd, sizeof cmd, "rm -rf %s %s", root, outp);
    const int rc = system(cmd);
    (void)rc;

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
