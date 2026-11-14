// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "build.h"

#include "sha256.h"
#include "zstd.h"

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

__attribute__((format(printf, 2, 3)))
bool bfail(BuildError* e, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->msg, sizeof e->msg, fmt, ap);
    va_end(ap);
    return false;
}

void put16(uint8_t* p, uint32_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }
void put64(uint8_t* p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = uint8_t(v >> (8 * i)); }

bool pwrite_all(int fd, const uint8_t* p, size_t n, uint64_t off) {
    while (n > 0) {
        const ssize_t w = pwrite(fd, p, n, off_t(off));
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (w == 0) return false;
        p += w;
        n -= size_t(w);
        off += uint64_t(w);
    }
    return true;
}

// Le exatamente n bytes; false se o arquivo acabar antes.
bool read_full(int fd, uint8_t* p, size_t n) {
    while (n > 0) {
        const ssize_t r = read(fd, p, n);
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (r == 0) return false;
        p += r;
        n -= size_t(r);
    }
    return true;
}

struct Bufs {
    uint8_t* index = nullptr;
    uint8_t* src = nullptr;
    uint8_t* comp = nullptr;
    ~Bufs() {
        free(index);
        free(src);
        free(comp);
    }
};

}  // namespace

bool build_package(const char* root, const ScanResult& scan, const uint8_t secret[64],
                   int out_fd, int level, BuildError* err) {
    if (level < 1 || level > 19) return bfail(err, "nivel do zstd fora de 1 a 19");
    const uint32_t n = scan.entry_count;
    uint64_t chunks64 = 0, names64 = 0;
    for (uint32_t i = 0; i < n; i++) {
        const ScanEntry& e = scan.entries[i];
        names64 += strlen(e.path);
        if (e.type == kTypeFile) chunks64 += (e.size + kChunkSize - 1) / kChunkSize;
    }
    if (n > kMaxFiles) return bfail(err, "mais de 4096 entradas");
    if (chunks64 > kMaxChunks) return bfail(err, "mais de 65536 chunks");
    if (names64 > kMaxNameBlock) return bfail(err, "bloco de nomes maior que 256 KiB");
    const size_t m = scan.manifest_size;
    if (m < 1 || m > kMaxManifestBytes) return bfail(err, "manifest invalido");
    const uint64_t isize64 = 16 + 48ull * n + 48ull * chunks64 + names64;
    if (isize64 > kMaxIndexBytes) return bfail(err, "indice grande demais");
    const uint32_t isize = uint32_t(isize64);
    const uint64_t idx_off = kHeaderSize + m;
    const uint64_t data_off = idx_off + isize;

    Bufs b;
    const size_t cap = ZSTD_compressBound(kChunkSize);
    b.index = (uint8_t*)calloc(isize, 1);
    b.src = (uint8_t*)malloc(kChunkSize);
    b.comp = (uint8_t*)malloc(cap);
    if (!b.index || !b.src || !b.comp) return bfail(err, "sem memoria");

    uint8_t* files = b.index + 16;
    uint8_t* chunks = files + 48ull * n;
    uint8_t* names = chunks + 48ull * chunks64;
    put32(b.index, n);
    put32(b.index + 4, uint32_t(chunks64));
    put64(b.index + 8, names64);

    uint32_t next_chunk = 0;
    uint64_t name_off = 0, run = 0;
    for (uint32_t i = 0; i < n; i++) {
        const ScanEntry& e = scan.entries[i];
        uint8_t* fe = files + 48ull * i;
        const size_t len = strlen(e.path);
        const uint32_t nch =
            e.type == kTypeFile ? uint32_t((e.size + kChunkSize - 1) / kChunkSize) : 0;
        put32(fe, uint32_t(name_off));
        put16(fe + 4, uint32_t(len));
        fe[6] = e.type;
        fe[7] = e.mode;
        put64(fe + 8, e.size);
        put32(fe + 16, next_chunk);
        put32(fe + 20, nch);
        memcpy(names + name_off, e.path, len);
        name_off += len;
        if (nch == 0) continue;

        char path[4096];
        if (snprintf(path, sizeof path, "%s/%s", root, e.path) >= int(sizeof path))
            return bfail(err, "caminho longo demais: %s", e.path);
        const int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) return bfail(err, "nao consegui abrir %s: %s", e.path, strerror(errno));
        struct stat st;
        const mode_t want_mode = e.mode ? 0755 : 0644;
        if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || uint64_t(st.st_size) != e.size ||
            (st.st_mode & 07777) != want_mode) {
            close(fd);
            return bfail(err, "%s mudou depois da varredura (tipo, tamanho ou modo)", e.path);
        }
        for (uint32_t j = 0; j < nch; j++) {
            const size_t want =
                j + 1 < nch ? kChunkSize : size_t(e.size - uint64_t(kChunkSize) * (nch - 1));
            if (!read_full(fd, b.src, want)) {
                close(fd);
                return bfail(err, "%s encolheu durante a leitura", e.path);
            }
            uint8_t* ce = chunks + 48ull * (next_chunk + j);
            sha256(b.src, want, ce + 16);
            const size_t c = ZSTD_compress(b.comp, cap, b.src, want, level);
            if (ZSTD_isError(c) || c < 1 || c > kChunkSize + 1024) {
                close(fd);
                return bfail(err, "zstd falhou em %s", e.path);
            }
            if (data_off + run + c + kSigBlockSize + kFooterSize > kMaxPackageBytes) {
                close(fd);
                return bfail(err, "pacote passaria de 2 GiB");
            }
            if (!pwrite_all(out_fd, b.comp, c, data_off + run)) {
                close(fd);
                return bfail(err, "falha ao gravar os dados: %s", strerror(errno));
            }
            put64(ce, run);
            put32(ce + 8, uint32_t(c));
            put32(ce + 12, uint32_t(want));
            run += c;
        }
        uint8_t extra;
        const ssize_t more = read(fd, &extra, 1);
        close(fd);
        if (more != 0) return bfail(err, "%s cresceu durante a leitura", e.path);
        next_chunk += nch;
    }

    const uint64_t sig_at = data_off + run;
    const uint64_t total = sig_at + kSigBlockSize + kFooterSize;
    uint8_t h[kHeaderSize];
    memset(h, 0, sizeof h);
    memcpy(h, "FSOAPPKG", 8);
    put32(h + 8, 1);
    put64(h + 16, total);
    put64(h + 24, kHeaderSize);
    put32(h + 32, uint32_t(m));
    put32(h + 36, isize);
    put64(h + 40, idx_off);
    put64(h + 48, data_off);

    // Assinatura: "FSA" || SHA-256(cabecalho || manifesto || indice)
    Sha256 sh;
    sh.init();
    sh.update(h, sizeof h);
    sh.update(scan.manifest, m);
    sh.update(b.index, isize);
    uint8_t msg[35];
    memcpy(msg, "FSA", 3);
    sh.finish(msg + 3);
    uint8_t sig[kSigBlockSize];
    memcpy(sig, secret + 32, 32);  // metade publica da chave secreta
    crypto_ed25519_sign(sig + 32, secret, msg, sizeof msg);

    uint8_t foot[kFooterSize];
    memset(foot, 0, sizeof foot);
    put64(foot, sig_at);
    put64(foot + 8, kSigBlockSize);
    memcpy(foot + 56, "FSOAPPKG", 8);

    if (!pwrite_all(out_fd, h, sizeof h, 0) ||
        !pwrite_all(out_fd, scan.manifest, m, kHeaderSize) ||
        !pwrite_all(out_fd, b.index, isize, idx_off) ||
        !pwrite_all(out_fd, sig, sizeof sig, sig_at) ||
        !pwrite_all(out_fd, foot, sizeof foot, total - kFooterSize))
        return bfail(err, "falha ao gravar o cabecalho, indice ou assinatura: %s", strerror(errno));
    return true;
}
