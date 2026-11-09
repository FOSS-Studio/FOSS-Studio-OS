// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "package.h"

#include <stdio.h>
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

static uint8_t pkg[16384];
static uint64_t total;
static uint32_t g_fc, g_cc;
static int extra_chunks = 0, data_extra = 0;
static const uint32_t IDX = 65;  // cabecalho 64 + manifesto de 1 byte

static void p16(size_t o, uint32_t v) { pkg[o] = uint8_t(v); pkg[o + 1] = uint8_t(v >> 8); }
static void p32(size_t o, uint32_t v) { for (int i = 0; i < 4; i++) pkg[o + i] = uint8_t(v >> (8 * i)); }
static void p64(size_t o, uint64_t v) { for (int i = 0; i < 8; i++) pkg[o + i] = uint8_t(v >> (8 * i)); }

static size_t foff(int i) { return IDX + 16 + 48 * i; }
static size_t coff(int k) { return IDX + 16 + 48 * g_fc + 48 * k; }
static size_t noff() { return IDX + 16 + 48 * g_fc + 48 * g_cc; }

struct FSpec {
    const char* name;
    int type;
    int mode;
    uint64_t size;
};

// Cada chunk comprimido tem 10 bytes (so estrutura; zstd nao e testado aqui).
static void build(const FSpec* f, int n) {
    uint32_t chunks = extra_chunks, names = 0;
    for (int i = 0; i < n; i++) {
        chunks += f[i].size ? uint32_t((f[i].size + 65535) / 65536) : 0;
        names += uint32_t(strlen(f[i].name));
    }
    g_fc = n;
    g_cc = chunks;
    const uint32_t isize = 16 + 48 * n + 48 * chunks + names;
    const uint32_t data = chunks * 10 + data_extra;
    const uint64_t sig_at = 64 + 1 + isize + data;
    total = sig_at + 96 + 64;

    memset(pkg, 0, sizeof pkg);
    memcpy(pkg, "FSOAPPKG", 8);
    p32(8, 1);
    p64(16, total);
    p64(24, 64);
    p32(32, 1);
    p32(36, isize);
    p64(40, 65);
    p64(48, 65 + isize);
    p64(total - 64, sig_at);
    p64(total - 64 + 8, 96);
    memcpy(pkg + total - 8, "FSOAPPKG", 8);

    p32(IDX, n);
    p32(IDX + 4, chunks);
    p64(IDX + 8, names);
    uint32_t nameoff = 0, k = 0;
    for (int i = 0; i < n; i++) {
        const size_t e = foff(i);
        const size_t len = strlen(f[i].name);
        const uint32_t nch = f[i].size ? uint32_t((f[i].size + 65535) / 65536) : 0;
        p32(e, nameoff);
        p16(e + 4, uint32_t(len));
        pkg[e + 6] = uint8_t(f[i].type);
        pkg[e + 7] = uint8_t(f[i].mode);
        p64(e + 8, f[i].size);
        p32(e + 16, k);
        p32(e + 20, nch);
        memcpy(pkg + noff() + nameoff, f[i].name, len);
        nameoff += uint32_t(len);
        for (uint32_t j = 0; j < nch; j++, k++) {
            const size_t c = coff(k);
            p64(c, uint64_t(k) * 10);
            p32(c + 8, 10);
            p32(c + 12, j + 1 < nch ? 65536 : uint32_t(f[i].size - 65536ull * (nch - 1)));
        }
    }
    for (int x = 0; x < extra_chunks; x++, k++) {
        const size_t c = coff(k);
        p64(c, uint64_t(k) * 10);
        p32(c + 8, 10);
        p32(c + 12, 65536);
    }
}

static void run(const char* name, PkgError code, uint32_t index) {
    Mem m{pkg, sizeof pkg};
    Source s{mem_read, &m, total};
    PackageLayout l;
    PackageError e;
    memset(&e, 0, sizeof e);
    Index ix;
    bool ok = read_layout(s, &l, &e) && read_index(s, l, &ix, &e);
    bool pass;
    if (code == PkgError::Ok) pass = ok;
    else pass = !ok && e.code == code && e.region == PkgRegion::Index && e.index == index;
    if (pass) {
        printf("ok %s\n", name);
    } else {
        printf("FALHOU %s: aceito=%d codigo=%d regiao=%d indice=%u (%s)\n", name, ok,
               int(e.code), int(e.region), e.index, e.detail);
        failures++;
    }
    if (ok) free_index(&ix);
}

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const FSpec kBase[] = {
    {"a.txt", 0, 0, 100},
    {"bin/calc", 0, 1, 70000},  // 2 chunks: 65536 e 4464
    {"empty", 0, 0, 0},
    {"emptydir", 1, 1, 0},
};

static char long128[129], long129[130];

int main() {
    memset(long128, 'a', 128);
    memset(long129, 'a', 129);

    // validos
    build(kBase, 4);
    run("valido", PkgError::Ok, 0);
    {
        Mem m{pkg, sizeof pkg};
        Source s{mem_read, &m, total};
        PackageLayout l;
        PackageError e;
        Index ix;
        bool ok = read_layout(s, &l, &e) && read_index(s, l, &ix, &e);
        check("acessores", ok);
        if (ok) {
            FileEntry f = file_entry(ix, 1);
            ChunkEntry c = chunk_entry(ix, 2);
            check("acessor-arquivo", f.name_len == 8 && memcmp(f.name, "bin/calc", 8) == 0 &&
                                         f.size == 70000 && f.first_chunk == 1 &&
                                         f.chunk_count == 2 && f.mode == 1 && f.type == 0);
            check("acessor-chunk", c.size == 4464 && c.comp_size == 10 && c.offset == 20);
            check("contagens", ix.file_count == 4 && ix.chunk_count == 3);
            free_index(&ix);
        }
    }
    build(nullptr, 0);
    run("indice-sem-arquivos", PkgError::Ok, 0);
    { FSpec f[] = {{long128, 0, 0, 0}}; build(f, 1); run("nome-128", PkgError::Ok, 0); }
    { FSpec f[] = {{"a-b", 0, 0, 0}, {"a/b", 0, 0, 0}}; build(f, 2); run("ordem-por-bytes", PkgError::Ok, 0); }
    { FSpec f[] = {{"d", 1, 1, 0}, {"e", 0, 0, 0}}; build(f, 2); run("dir-vazio-e-irmao", PkgError::Ok, 0); }

    // nomes
    { FSpec f[] = {{long129, 0, 0, 0}}; build(f, 1); run("nome-129", PkgError::BadName, 0); }
    { FSpec f[] = {{"A.txt", 0, 0, 0}}; build(f, 1); run("nome-maiuscula", PkgError::BadName, 0); }
    { FSpec f[] = {{"../x", 0, 0, 0}}; build(f, 1); run("nome-ponto-ponto", PkgError::BadName, 0); }
    { FSpec f[] = {{"a//b", 0, 0, 0}}; build(f, 1); run("nome-barra-dupla", PkgError::BadName, 0); }
    { FSpec f[] = {{"/a", 0, 0, 0}}; build(f, 1); run("nome-absoluto", PkgError::BadName, 0); }
    { FSpec f[] = {{"a/", 0, 0, 0}}; build(f, 1); run("nome-barra-fim", PkgError::BadName, 0); }
    build(kBase, 4); p16(foff(0) + 4, 0);
    run("nome-tamanho-zero", PkgError::BadName, 0);
    build(kBase, 4); p32(foff(1), 99);
    run("nome-offset-errado", PkgError::BadOffset, 1);

    // ordem e repeticao
    { FSpec f[] = {{"b", 0, 0, 0}, {"a", 0, 0, 0}}; build(f, 2); run("fora-de-ordem", PkgError::NamesNotSorted, 1); }
    { FSpec f[] = {{"a", 0, 0, 0}, {"a", 0, 0, 0}}; build(f, 2); run("repetido", PkgError::DuplicateName, 1); }
    { FSpec f[] = {{"a/b", 0, 0, 0}, {"a-b", 0, 0, 0}}; build(f, 2); run("ordem-por-bytes-invertida", PkgError::NamesNotSorted, 1); }
    { FSpec f[] = {{"d", 1, 1, 0}, {"d/x", 0, 0, 0}}; build(f, 2); run("dir-nao-vazio", PkgError::DirNotEmpty, 0); }
    { FSpec f[] = {{"d", 1, 1, 0}, {"d-x", 0, 0, 0}, {"d/x", 0, 0, 0}}; build(f, 3); run("dir-nao-vazio-nao-adjacente", PkgError::DirNotEmpty, 0); }
    { FSpec f[] = {{"a", 0, 0, 0}, {"a/b", 0, 0, 0}}; build(f, 2); run("arquivo-usado-como-dir", PkgError::BadName, 0); }

    // tipo e modo
    build(kBase, 4); pkg[foff(0) + 6] = 2;
    run("tipo-2", PkgError::BadMode, 0);
    build(kBase, 4); pkg[foff(0) + 7] = 2;
    run("modo-2", PkgError::BadMode, 0);
    { FSpec f[] = {{"d", 1, 0, 0}}; build(f, 1); run("dir-modo-0", PkgError::BadMode, 0); }

    // tamanhos e sequencia de chunks
    { FSpec f[] = {{"d", 1, 1, 5}}; build(f, 1); run("dir-com-tamanho", PkgError::BadFileSize, 0); }
    build(kBase, 4); p32(foff(0) + 20, 2);
    run("chunks-nao-batem", PkgError::BadFileSize, 0);
    build(kBase, 4); p64(foff(0) + 8, (1ull << 30) + 1);
    run("arquivo-maior-que-1gib", PkgError::LimitExceeded, 0);
    build(kBase, 4); p32(foff(1) + 16, 5);
    run("primeiro-chunk-errado", PkgError::BadChunkRun, 1);
    build(kBase, 4); p32(coff(1) + 12, 65535);
    run("chunk-nao-ultimo-curto", PkgError::BadChunkSize, 1);
    build(kBase, 4); p32(coff(2) + 12, 4465);
    run("chunk-ultimo-errado", PkgError::BadChunkSize, 2);
    build(kBase, 4); pkg[foff(0) + 30] = 1;
    run("reservado-da-entrada", PkgError::BadReserved, 0);
    extra_chunks = 1; build(kBase, 4); run("chunk-sobrando", PkgError::BadChunkRun, 0);
    extra_chunks = 0;

    // tabela de chunks e dados
    build(kBase, 4); p64(coff(0), 5);
    run("chunk-offset-errado", PkgError::BadOffset, 0);
    build(kBase, 4); p32(coff(0) + 8, 0);
    run("chunk-comp-zero", PkgError::BadChunkSize, 0);
    build(kBase, 4); p32(coff(0) + 8, 65536 + 1025);
    run("chunk-comp-grande", PkgError::BadChunkSize, 0);
    data_extra = 5; build(kBase, 4); run("dados-nao-batem", PkgError::BadOffset, 0);
    data_extra = 0;

    // cabecalho do indice
    build(kBase, 4); p32(IDX, 4097);
    run("arquivos-4097", PkgError::LimitExceeded, 0);
    build(kBase, 4); p32(IDX + 4, 65537);
    run("chunks-65537", PkgError::LimitExceeded, 0);
    build(kBase, 4); p64(IDX + 8, 262145);
    run("nomes-acima-de-256kib", PkgError::LimitExceeded, 0);
    build(kBase, 4); p32(IDX, 5);
    run("contagem-nao-bate-com-tamanho", PkgError::BadOffset, 0);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
