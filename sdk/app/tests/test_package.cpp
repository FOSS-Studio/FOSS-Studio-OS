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

static bool fail_read(void*, uint64_t, void*, size_t) { return false; }

static uint8_t pkg[32768];
static uint64_t total;
static uint64_t sig_at;  // onde fica a assinatura

static void p32(size_t off, uint32_t v) {
    for (int i = 0; i < 4; i++) pkg[off + i] = uint8_t(v >> (8 * i));
}

static void p64(size_t off, uint64_t v) {
    for (int i = 0; i < 8; i++) pkg[off + i] = uint8_t(v >> (8 * i));
}

// Monta um pacote estruturalmente valido: manifesto m, indice i, dados d.
static void build(uint32_t m, uint32_t i, uint32_t d) {
    memset(pkg, 0, sizeof pkg);
    memcpy(pkg, "FSOAPPKG", 8);
    sig_at = 64 + m + i + d;
    total = sig_at + 96 + 64;
    p32(8, 1);
    p32(12, 0);
    p64(16, total);
    p64(24, 64);
    p32(32, m);
    p32(36, i);
    p64(40, 64 + m);
    p64(48, 64 + m + i);
    p64(total - 64, sig_at);
    p64(total - 64 + 8, 96);
    memcpy(pkg + total - 8, "FSOAPPKG", 8);
}

static void expect(const char* name, uint64_t size, PkgError code, PkgRegion region) {
    Mem m{pkg, sizeof pkg};
    Source s{mem_read, &m, size};
    PackageLayout l;
    PackageError e;
    memset(&e, 0, sizeof e);
    bool ok = read_layout(s, &l, &e);
    if (code == PkgError::Ok) {
        if (ok) printf("ok %s\n", name);
        else { printf("FALHOU %s: codigo=%d (%s)\n", name, int(e.code), e.detail); failures++; }
        return;
    }
    if (!ok && e.code == code && e.region == region) printf("ok %s\n", name);
    else {
        printf("FALHOU %s: aceito=%d codigo=%d regiao=%d (%s)\n", name, ok, int(e.code),
               int(e.region), e.detail);
        failures++;
    }
}

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

int main() {
    const PkgRegion H = PkgRegion::Header, F = PkgRegion::Footer;

    // validos
    build(100, 16, 500);
    expect("valido", total, PkgError::Ok, H);
    {
        Mem m{pkg, sizeof pkg};
        Source s{mem_read, &m, total};
        PackageLayout l;
        PackageError e;
        read_layout(s, &l, &e);
        check("campos", l.file_size == total && l.manifest_off == 64 && l.manifest_size == 100 &&
                            l.index_off == 164 && l.index_size == 16 && l.data_off == 180 &&
                            l.data_size == 500 && l.sig_off == 680);
    }
    build(1, 16, 0);
    expect("minimo-sem-dados", total, PkgError::Ok, H);
    build(16384, 16, 0);
    expect("manifesto-16384", total, PkgError::Ok, H);

    // tamanho do arquivo
    build(100, 16, 500);
    expect("curto", 100, PkgError::Truncated, F);
    expect("2gib-mais-1", (2ull << 30) + 1, PkgError::TooLarge, F);
    {
        Mem m{pkg, sizeof pkg};
        Source s{fail_read, &m, total};
        PackageLayout l;
        PackageError e;
        bool ok = read_layout(s, &l, &e);
        check("leitura-falha", !ok && e.code == PkgError::ReadFailed);
    }

    // rodape
    build(100, 16, 500);
    pkg[total - 1] ^= 1;
    expect("rodape-magia", total, PkgError::BadMagic, F);
    build(100, 16, 500);
    pkg[total - 64 + 20] = 1;
    expect("rodape-reservado", total, PkgError::BadReserved, F);
    build(100, 16, 500);
    pkg[total - 64 + 55] = 1;
    expect("rodape-reservado-fim", total, PkgError::BadReserved, F);
    build(100, 16, 500);
    p64(total - 64 + 8, 95);
    expect("rodape-tam-assinatura", total, PkgError::BadOffset, F);
    build(100, 16, 500);
    p64(total - 64, sig_at + 1);
    expect("rodape-offset-assinatura", total, PkgError::BadOffset, F);

    // cabecalho
    build(100, 16, 500);
    pkg[0] = 'X';
    expect("cab-magia", total, PkgError::BadMagic, H);
    build(100, 16, 500);
    p32(8, 2);
    expect("cab-versao", total, PkgError::BadVersion, H);
    build(100, 16, 500);
    p32(12, 1);
    expect("cab-flags", total, PkgError::BadFlags, H);
    build(100, 16, 500);
    pkg[60] = 1;
    expect("cab-reservado", total, PkgError::BadReserved, H);
    build(100, 16, 500);
    p64(16, total + 1);
    expect("cab-tamanho-total", total, PkgError::BadOffset, H);
    build(100, 16, 500);
    p64(24, 65);
    expect("cab-offset-manifesto", total, PkgError::BadOffset, H);
    build(100, 16, 500);
    p64(40, 165);
    expect("cab-offset-indice", total, PkgError::BadOffset, H);
    build(100, 16, 500);
    p64(48, 181);
    expect("cab-offset-dados", total, PkgError::BadOffset, H);

    // tamanhos
    build(100, 16, 500);
    p32(32, 16385);
    expect("manifesto-16385", total, PkgError::LimitExceeded, H);
    build(100, 16, 500);
    p32(32, 0);
    expect("manifesto-zero", total, PkgError::BadOffset, H);
    build(100, 16, 500);
    p32(36, kMaxIndexBytes + 1);
    expect("indice-acima-do-limite", total, PkgError::LimitExceeded, H);
    build(100, 16, 500);
    p32(36, 15);
    expect("indice-menor-que-16", total, PkgError::BadOffset, H);
    // indice declarado maior que o arquivo: dados passariam da assinatura
    build(100, 16, 500);
    p32(36, 16 + 600);
    p64(48, 64 + 100 + 16 + 600);
    expect("indice-passa-da-assinatura", total, PkgError::BadOffset, H);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
