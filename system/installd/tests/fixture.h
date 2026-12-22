// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Montagem de pacotes .app e de uma raiz de registro para os testes do installd.
#pragma once
#include "build.h"
#include "registry.h"
#include "scan.h"

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}

// Sob AddressSanitizer o filho decodificador nao pode ter limite de memoria nem seccomp (o runtime do
// sanitizer reserva enderecos demais e usa syscalls que o filtro mata). As provas do filtro e do limite
// ficam em test_harden (sem sanitizer); os outros testes rodam o filho so com troca de uid.
#if defined(__SANITIZE_ADDRESS__)
#define FX_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define FX_ASAN 1
#endif
#endif
#ifndef FX_ASAN
#define FX_ASAN 0
#endif

// No Android (bionic) o alocador e o runtime usam chamadas que a lista do filtro nao tem (a lista e para
// a libc da imagem, glibc estatica) e o processo ja passa de 64 MiB de enderecos. Entao, la, o filho dos
// testes de worker/daemon roda sem seccomp e sem limite de memoria; as provas do filtro e do limite
// (com chamadas diretas, sem libc) ficam em test_harden.
#if defined(__ANDROID__)
#define FX_LAX_CHILD 1
#else
#define FX_LAX_CHILD FX_ASAN
#endif

struct Fixture {
    char base[200];
    uint8_t sec[64], pub[32];
    int n = 0;

    bool init() {
        const char* t = getenv("TMPDIR");
        snprintf(base, sizeof base, "%s/instdXXXXXX", t && *t ? t : "/tmp");
        if (!mkdtemp(base)) return false;
        uint8_t seed[32];
        for (int i = 0; i < 32; i++) seed[i] = uint8_t(i + 7);
        crypto_ed25519_key_pair(sec, pub, seed);
        return true;
    }
    void cleanup() {
        char c[400];
        snprintf(c, sizeof c, "rm -rf %s", base);
        if (system(c) != 0) printf("limpeza falhou\n");
    }
    // Raiz nova com registro; devolve o caminho em out.
    bool new_root(char* out, size_t cap) {
        snprintf(out, cap, "%s/root%d", base, ++n);
        mkdir(out, 0755);
        char p[400];
        snprintf(p, sizeof p, "%s/data", out);
        mkdir(p, 0755);
        return reg_init(out) == RegError::Ok;
    }
    static void wr(const char* path, const void* d, size_t len, mode_t mode) {
        const int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd >= 0) {
            const ssize_t w = write(fd, d, len);
            (void)w;
            close(fd);
        }
        chmod(path, mode);
    }
    // Pacote com `extra` KiB de dados quase incompressiveis (varios chunks de 64 KiB se for grande).
    bool make_pkg(const char* id, const char* version, uint32_t seed, size_t extra_kib, char* out, size_t cap) {
        char src[300], p[400], man[800];
        snprintf(src, sizeof src, "%s/src%d", base, ++n);
        mkdir(src, 0755);
        snprintf(p, sizeof p, "%s/bin", src);
        mkdir(p, 0755);
        snprintf(man, sizeof man,
                 "format = 1\nid = \"%s\"\nname = \"Calc\"\nversion = \"%s\"\n"
                 "architecture = \"aarch64\"\ntype = \"app\"\napi_min = 1\napi_target = 1\n"
                 "category = \"tools\"\nexecutable = \"bin/calc\"\nlicense = \"MIT\"\n", id, version);
        snprintf(p, sizeof p, "%s/manifest", src);
        wr(p, man, strlen(man), 0644);
        char elf[64];
        snprintf(elf, sizeof elf, "ELF-%s", version);
        snprintf(p, sizeof p, "%s/bin/calc", src);
        wr(p, elf, strlen(elf), 0755);
        const size_t sz = extra_kib * 1024;
        uint8_t* data = static_cast<uint8_t*>(malloc(sz ? sz : 1));
        uint32_t s = seed;
        for (size_t i = 0; i < sz; i++) { s = s * 1664525u + 1013904223u; data[i] = uint8_t(s >> 24); }
        snprintf(p, sizeof p, "%s/data.bin", src);
        wr(p, data, sz, 0644);
        free(data);
        ScanResult sr;
        if (!scan_dir(src, &sr)) { scan_free(&sr); return false; }
        snprintf(out, cap, "%s/p%d.app", base, ++n);
        const int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        BuildError be;
        const bool ok = fd >= 0 && build_package(src, sr, sec, fd, 1, &be);
        if (fd >= 0) close(fd);
        scan_free(&sr);
        return ok;
    }
};

// Le o registro: devolve o uid do app, ou 0.
static inline uint32_t fx_uid_of(const char* root, const char* id) {
    AppRecord rec;
    return reg_read_app(root, id, &rec) == RegError::Ok ? rec.uid : 0;
}
