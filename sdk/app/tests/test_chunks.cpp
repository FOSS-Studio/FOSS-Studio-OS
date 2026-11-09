// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "package.h"
#include "sha256.h"
#include "zstd.h"

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

struct Mem {
    const uint8_t* p;
    size_t n;
};

static bool mem_read(void* c, uint64_t off, void* buf, size_t n) {
    Mem* m = (Mem*)c;
    if (off > m->n || n > m->n - off) return false;
    memcpy(buf, m->p + off, n);
    return true;
}

static uint8_t pkg[1 << 19];
static uint64_t total, data_off, sig_at, idx_off;
static uint8_t g_pub[32], g_sec[64];
static char man[1024];
static int g_tail = 0, g_bad_hash = -1;
static uint64_t g_offs[4];
static Mem g_mem;
static Source g_src;

static void p16(size_t o, uint32_t v) { pkg[o] = uint8_t(v); pkg[o + 1] = uint8_t(v >> 8); }
static void p32(size_t o, uint32_t v) { for (int i = 0; i < 4; i++) pkg[o + i] = uint8_t(v >> (8 * i)); }
static void p64(size_t o, uint64_t v) { for (int i = 0; i < 8; i++) pkg[o + i] = uint8_t(v >> (8 * i)); }

struct FS {
    const char* name;
    int mode;
    uint32_t size;
};

static const FS kF[3] = {{"bin/calc", 1, 70000}, {"icon.png", 0, 100}, {"rnd.bin", 0, 65536}};
static const int kCf[4] = {0, 0, 1, 2};                    // arquivo de cada chunk
static const uint32_t kCoff[4] = {0, 65536, 0, 0};         // posicao dentro do arquivo
static const uint32_t kCsz[4] = {65536, 4464, 100, 65536}; // tamanho descomprimido

static uint8_t expect_[3][70000];

static void content(int f, uint8_t* o, size_t n) {
    uint32_t s = 12345;
    for (size_t i = 0; i < n; i++) {
        if (f == 0) {
            o[i] = uint8_t((i * 7) % 251);
        } else if (f == 1) {
            o[i] = uint8_t(i % 13);
        } else {
            s = s * 1664525u + 1013904223u;
            o[i] = uint8_t(s >> 24);
        }
    }
}

static void build() {
    strcpy(man,
           "format = 1\nid = \"br.exemplo.app\"\nname = \"Calculator\"\n"
           "version = \"1.0.0\"\narchitecture = \"aarch64\"\ntype = \"app\"\n"
           "api_min = 1\napi_target = 1\ncategory = \"tools\"\n"
           "executable = \"bin/calc\"\nicon = \"icon.png\"\nlicense = \"MIT\"\n");
    const size_t m = strlen(man);
    const uint32_t names = 23;  // 8 + 8 + 7
    const uint32_t isz = 16 + 48 * 3 + 48 * 4 + names;
    idx_off = 64 + m;
    data_off = idx_off + isz;
    memset(pkg, 0, sizeof pkg);

    static uint8_t hashes[4][32];
    uint32_t comps[4];
    uint64_t run = 0;
    int k = 0;
    for (int f = 0; f < 3; f++) {
        content(f, expect_[f], kF[f].size);
        const uint32_t nch = (kF[f].size + 65535) / 65536;
        for (uint32_t j = 0; j < nch; j++, k++) {
            const size_t off = size_t(j) * 65536;
            const size_t len = (kF[f].size - off < 65536) ? (kF[f].size - off) : 65536;
            sha256(expect_[f] + off, len, hashes[k]);
            size_t c = ZSTD_compress(pkg + data_off + run, sizeof pkg - data_off - run,
                                     expect_[f] + off, len, 3);
            if (ZSTD_isError(c)) {
                printf("erro no zstd ao montar o pacote\n");
                exit(1);
            }
            if (k == 0 && g_tail) {
                memset(pkg + data_off + run + c, 0, size_t(g_tail));
                c += size_t(g_tail);
            }
            g_offs[k] = run;
            comps[k] = uint32_t(c);
            run += c;
        }
    }
    if (g_bad_hash >= 0) hashes[g_bad_hash][0] ^= 1;

    sig_at = data_off + run;
    total = sig_at + 96 + 64;
    memcpy(pkg, "FSOAPPKG", 8);
    p32(8, 1);
    p64(16, total);
    p64(24, 64);
    p32(32, uint32_t(m));
    p32(36, isz);
    p64(40, idx_off);
    p64(48, data_off);
    p64(total - 64, sig_at);
    p64(total - 64 + 8, 96);
    memcpy(pkg + total - 8, "FSOAPPKG", 8);
    memcpy(pkg + 64, man, m);

    p32(idx_off, 3);
    p32(idx_off + 4, 4);
    p64(idx_off + 8, names);
    uint32_t no = 0, first = 0;
    for (int f = 0; f < 3; f++) {
        const size_t e = idx_off + 16 + 48 * f;
        const size_t len = strlen(kF[f].name);
        const uint32_t nch = (kF[f].size + 65535) / 65536;
        p32(e, no);
        p16(e + 4, uint32_t(len));
        pkg[e + 6] = 0;
        pkg[e + 7] = uint8_t(kF[f].mode);
        p64(e + 8, kF[f].size);
        p32(e + 16, first);
        p32(e + 20, nch);
        memcpy(pkg + idx_off + 16 + 48 * 3 + 48 * 4 + no, kF[f].name, len);
        no += uint32_t(len);
        first += nch;
    }
    for (int c = 0; c < 4; c++) {
        const size_t ce = idx_off + 16 + 48 * 3 + 48 * c;
        p64(ce, g_offs[c]);
        p32(ce + 8, comps[c]);
        p32(ce + 12, kCsz[c]);
        memcpy(pkg + ce + 16, hashes[c], 32);
    }

    // A assinatura cobre cabecalho + manifesto + indice (nao os dados).
    Sha256 h;
    h.init();
    h.update(pkg, data_off);
    uint8_t msg[35];
    memcpy(msg, "FSA", 3);
    h.finish(msg + 3);
    memcpy(pkg + sig_at, g_pub, 32);
    crypto_ed25519_sign(pkg + sig_at + 32, g_sec, msg, sizeof msg);
}

static VerifiedPackage* verify(PackageError* e) {
    g_mem.p = pkg;
    g_mem.n = total;
    g_src.read = mem_read;
    g_src.ctx = &g_mem;
    g_src.size = total;
    memset(e, 0, sizeof *e);
    return verify_package(g_src, e);
}

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint8_t sink_buf[200000];
static size_t sink_n;
static bool sink(void*, const uint8_t* d, size_t n) {
    if (sink_n + n > sizeof sink_buf) return false;
    memcpy(sink_buf + sink_n, d, n);
    sink_n += n;
    return true;
}
static bool sink_fail(void*, const uint8_t*, size_t) { return false; }

static void expect_chunk_err(const char* name, uint32_t k, PkgError code) {
    PackageError e;
    VerifiedPackage* vp = verify(&e);
    if (!vp) {
        printf("FALHOU %s: verify falhou codigo=%d (%s)\n", name, int(e.code), e.detail);
        failures++;
        return;
    }
    uint8_t out[kChunkSize];
    memset(out, 0xAA, sizeof out);
    uint32_t n = 0;
    memset(&e, 0, sizeof e);
    bool ok = read_chunk(*vp, k, out, &n, &e);
    bool pass = !ok && e.code == code && e.region == PkgRegion::Chunk && e.index == k && n == 0;
    if (pass && code != PkgError::BadOffset) {
        for (size_t i = 0; i < sizeof out; i++)
            if (out[i] != 0 && code != PkgError::ChunkDecompressFailed) pass = false;
    }
    if (pass) printf("ok %s\n", name);
    else {
        printf("FALHOU %s: aceito=%d codigo=%d regiao=%d indice=%u (%s)\n", name, ok,
               int(e.code), int(e.region), e.index, e.detail);
        failures++;
    }
    free_verified(vp);
}

int main() {
    uint8_t seed[32];
    for (int i = 0; i < 32; i++) seed[i] = uint8_t(i + 1);
    crypto_ed25519_key_pair(g_sec, g_pub, seed);

    build();
    PackageError e;
    VerifiedPackage* vp = verify(&e);
    if (!vp) {
        printf("FALHOU pacote base nao verifica: codigo=%d (%s)\n", int(e.code), e.detail);
        return 1;
    }
    check("verifica", true);

    uint8_t out[kChunkSize];
    for (uint32_t k = 0; k < 4; k++) {
        uint32_t n = 0;
        bool ok = read_chunk(*vp, k, out, &n, &e);
        char nm[64];
        snprintf(nm, sizeof nm, "chunk-%u-confere", k);
        check(nm, ok && n == kCsz[k] && memcmp(out, expect_[kCf[k]] + kCoff[k], n) == 0);
    }
    for (uint32_t f = 0; f < 3; f++) {
        sink_n = 0;
        bool ok = read_file(*vp, f, sink, nullptr, &e);
        char nm[64];
        snprintf(nm, sizeof nm, "arquivo-%u-confere", f);
        check(nm, ok && sink_n == kF[f].size && memcmp(sink_buf, expect_[f], sink_n) == 0);
    }
    {
        uint32_t n = 0;
        check("chunk-fora-da-tabela", !read_chunk(*vp, 4, out, &n, &e) && e.code == PkgError::LimitExceeded);
        check("arquivo-fora-da-tabela", !read_file(*vp, 3, sink, nullptr, &e) && e.code == PkgError::LimitExceeded);
        check("destino-recusa", !read_file(*vp, 0, sink_fail, nullptr, &e) &&
                                    e.code == PkgError::SinkFailed && e.index == 0);
    }
    free_verified(vp);

    // quadro com 3 bytes de sobra (indice e assinatura consistentes)
    g_tail = 3;
    build();
    expect_chunk_err("quadro-com-sobra", 0, PkgError::ChunkDecompressFailed);
    g_tail = 0;

    // hash errado no indice (assinado): so o chunk 1 falha; o 0 ja saiu verificado
    g_bad_hash = 1;
    build();
    expect_chunk_err("hash-do-indice-errado", 1, PkgError::ChunkHashMismatch);
    {
        vp = verify(&e);
        if (vp) {
            sink_n = 0;
            bool ok = read_file(*vp, 0, sink, nullptr, &e);
            check("nada-sem-verificar-chega-ao-destino",
                  !ok && e.code == PkgError::ChunkHashMismatch && e.index == 1 && sink_n == 65536);
            free_verified(vp);
        } else {
            check("nada-sem-verificar-chega-ao-destino", false);
        }
    }
    g_bad_hash = -1;

    // dados adulterados depois de assinar (a assinatura nao cobre os dados)
    build();
    pkg[data_off + g_offs[3] + 200] ^= 1;
    expect_chunk_err("dado-adulterado", 3, PkgError::ChunkHashMismatch);

    build();
    pkg[data_off + g_offs[0]] ^= 1;
    expect_chunk_err("magia-do-quadro", 0, PkgError::ChunkDecompressFailed);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
