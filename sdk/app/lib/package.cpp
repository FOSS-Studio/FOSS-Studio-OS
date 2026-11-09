// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "package.h"

#include <stdlib.h>
#include <string.h>

namespace {

const uint8_t kMagic[8] = {'F', 'S', 'O', 'A', 'P', 'P', 'K', 'G'};

bool fail(PackageError* e, PkgError code, PkgRegion region, const char* detail) {
    memset(e, 0, sizeof *e);
    e->code = code;
    e->region = region;
    size_t n = strlen(detail);
    if (n > sizeof e->detail - 1) n = sizeof e->detail - 1;
    memcpy(e->detail, detail, n);
    return false;
}

uint32_t le32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
           (uint32_t(p[3]) << 24);
}

uint64_t le64(const uint8_t* p) {
    return uint64_t(le32(p)) | (uint64_t(le32(p + 4)) << 32);
}

bool all_zero(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (p[i] != 0) return false;
    return true;
}

}  // namespace

bool read_layout(const Source& src, PackageLayout* out, PackageError* err) {
    const uint64_t size = src.size;
    if (size > kMaxPackageBytes) return fail(err, PkgError::TooLarge, PkgRegion::Footer, "mais de 2 GiB");
    if (size < kMinPackageBytes) return fail(err, PkgError::Truncated, PkgRegion::Footer, "arquivo curto");

    // Rodape primeiro: se o fim esta cortado, nem olhamos o resto.
    uint8_t f[kFooterSize];
    if (!src.read(src.ctx, size - kFooterSize, f, sizeof f))
        return fail(err, PkgError::ReadFailed, PkgRegion::Footer, "leitura do rodape");
    if (memcmp(f + 56, kMagic, 8) != 0)
        return fail(err, PkgError::BadMagic, PkgRegion::Footer, "magia final");
    if (!all_zero(f + 16, 40))
        return fail(err, PkgError::BadReserved, PkgRegion::Footer, "reservado");
    const uint64_t sig_off = le64(f);
    if (le64(f + 8) != kSigBlockSize)
        return fail(err, PkgError::BadOffset, PkgRegion::Footer, "tamanho da assinatura");
    if (sig_off != size - kSigBlockSize - kFooterSize)
        return fail(err, PkgError::BadOffset, PkgRegion::Footer, "offset da assinatura");

    uint8_t h[kHeaderSize];
    if (!src.read(src.ctx, 0, h, sizeof h))
        return fail(err, PkgError::ReadFailed, PkgRegion::Header, "leitura do cabecalho");
    if (memcmp(h, kMagic, 8) != 0)
        return fail(err, PkgError::BadMagic, PkgRegion::Header, "magia");
    if (le32(h + 8) != 1)
        return fail(err, PkgError::BadVersion, PkgRegion::Header, "versao do conteiner");
    if (le32(h + 12) != 0)
        return fail(err, PkgError::BadFlags, PkgRegion::Header, "flags");
    if (!all_zero(h + 56, 8))
        return fail(err, PkgError::BadReserved, PkgRegion::Header, "reservado");
    if (le64(h + 16) != size)
        return fail(err, PkgError::BadOffset, PkgRegion::Header, "tamanho total");

    // Limites antes de qualquer conta com offsets.
    const uint32_t msize = le32(h + 32);
    const uint32_t isize = le32(h + 36);
    if (msize > kMaxManifestBytes)
        return fail(err, PkgError::LimitExceeded, PkgRegion::Header, "manifesto > 16 KiB");
    if (msize == 0)
        return fail(err, PkgError::BadOffset, PkgRegion::Header, "manifesto vazio");
    if (isize > kMaxIndexBytes)
        return fail(err, PkgError::LimitExceeded, PkgRegion::Header, "indice grande demais");
    if (isize < 16)
        return fail(err, PkgError::BadOffset, PkgRegion::Header, "indice menor que 16");

    // Regioes coladas, sem buracos.
    if (le64(h + 24) != kHeaderSize)
        return fail(err, PkgError::BadOffset, PkgRegion::Header, "offset do manifesto");
    const uint64_t index_off = le64(h + 40);
    if (index_off != kHeaderSize + msize)
        return fail(err, PkgError::BadOffset, PkgRegion::Header, "offset do indice");
    const uint64_t data_off = le64(h + 48);
    if (data_off != index_off + isize)
        return fail(err, PkgError::BadOffset, PkgRegion::Header, "offset dos dados");
    if (data_off > sig_off)
        return fail(err, PkgError::BadOffset, PkgRegion::Header, "dados alem da assinatura");

    out->file_size = size;
    out->manifest_off = kHeaderSize;
    out->manifest_size = msize;
    out->index_off = index_off;
    out->index_size = isize;
    out->data_off = data_off;
    out->data_size = sig_off - data_off;
    out->sig_off = sig_off;
    return true;
}

// ---- Parte 5b: indice ----

namespace {

bool ifail(PackageError* e, PkgError code, uint32_t index, const char* detail) {
    memset(e, 0, sizeof *e);
    e->code = code;
    e->region = PkgRegion::Index;
    e->index = index;
    size_t n = strlen(detail);
    if (n > sizeof e->detail - 1) n = sizeof e->detail - 1;
    memcpy(e->detail, detail, n);
    return false;
}

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }

// Mesmas regras de caminho do manifesto (executable e icon).
bool valid_entry_name(const uint8_t* p, size_t n) {
    if (n == 0) return false;
    size_t comp = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i == n || p[i] == '/') {
            size_t len = i - comp;
            if (len == 0) return false;
            if (len == 1 && p[comp] == '.') return false;
            if (len == 2 && p[comp] == '.' && p[comp + 1] == '.') return false;
            comp = i + 1;
        } else {
            uint8_t c = p[i];
            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                  c == '-' || c == '_'))
                return false;
        }
    }
    return true;
}

int cmp_name(const uint8_t* a, size_t an, const uint8_t* b, size_t bn) {
    size_t n = an < bn ? an : bn;
    int c = memcmp(a, b, n);
    if (c != 0) return c;
    return an < bn ? -1 : (an > bn ? 1 : 0);
}

bool check_index(const uint8_t* files, const uint8_t* chunks, const uint8_t* names,
                 uint32_t fc, uint32_t cc, uint64_t nsz, uint64_t data_size,
                 PackageError* err) {
    uint32_t next_chunk = 0;
    uint64_t name_run = 0;
    const uint8_t* prev = nullptr;
    size_t prev_len = 0;

    for (uint32_t i = 0; i < fc; i++) {
        const uint8_t* e = files + 48ull * i;
        const uint32_t name_off = le32(e);
        const uint32_t name_len = le16(e + 4);
        const uint8_t type = e[6], mode = e[7];
        const uint64_t size = le64(e + 8);
        const uint32_t first = le32(e + 16);
        const uint32_t nch = le32(e + 20);

        if (!all_zero(e + 24, 24)) return ifail(err, PkgError::BadReserved, i, "reservado da entrada");
        if (name_off != name_run) return ifail(err, PkgError::BadOffset, i, "offset do nome");
        if (name_len < 1 || name_len > 128) return ifail(err, PkgError::BadName, i, "tamanho do nome");
        if (uint64_t(name_off) + name_len > nsz) return ifail(err, PkgError::BadOffset, i, "nome fora do bloco");
        const uint8_t* name = names + name_off;
        if (!valid_entry_name(name, name_len)) return ifail(err, PkgError::BadName, i, "caminho invalido");
        name_run += name_len;

        if (prev) {
            int c = cmp_name(name, name_len, prev, prev_len);
            if (c == 0) return ifail(err, PkgError::DuplicateName, i, "nome repetido");
            if (c < 0) return ifail(err, PkgError::NamesNotSorted, i, "fora de ordem");
        }
        prev = name;
        prev_len = name_len;

        if (type > kTypeDir) return ifail(err, PkgError::BadMode, i, "tipo");
        if (mode > 1) return ifail(err, PkgError::BadMode, i, "modo");
        if (type == kTypeDir && mode != 1) return ifail(err, PkgError::BadMode, i, "diretorio sem 0755");

        if (size > kMaxFileBytes) return ifail(err, PkgError::LimitExceeded, i, "arquivo > 1 GiB");
        if (type == kTypeDir && size != 0) return ifail(err, PkgError::BadFileSize, i, "diretorio com tamanho");
        const uint64_t expected = (size + kChunkSize - 1) / kChunkSize;
        if (nch != expected) return ifail(err, PkgError::BadFileSize, i, "chunks nao batem com o tamanho");
        if (first != next_chunk) return ifail(err, PkgError::BadChunkRun, i, "primeiro chunk fora de sequencia");
        if (uint64_t(next_chunk) + nch > cc) return ifail(err, PkgError::BadChunkRun, i, "chunks alem da tabela");

        for (uint32_t j = 0; j < nch; j++) {
            const uint8_t* ce = chunks + 48ull * (first + j);
            const uint64_t want = (j + 1 < nch) ? kChunkSize : size - uint64_t(kChunkSize) * (nch - 1);
            if (le32(ce + 12) != want) return ifail(err, PkgError::BadChunkSize, first + j, "tamanho do chunk");
        }
        next_chunk += nch;
    }
    if (name_run != nsz) return ifail(err, PkgError::BadOffset, 0, "bloco de nomes com sobra");
    if (next_chunk != cc) return ifail(err, PkgError::BadChunkRun, 0, "chunks sobrando");

    // Nenhuma entrada pode ser prefixo de diretorio de outra (por ordem,
    // quem tem o prefixo vem depois).
    for (uint32_t i = 0; i < fc; i++) {
        const uint8_t* ei = files + 48ull * i;
        const uint8_t* ni = names + le32(ei);
        const size_t li = le16(ei + 4);
        for (uint32_t j = i + 1; j < fc; j++) {
            const uint8_t* ej = files + 48ull * j;
            const size_t lj = le16(ej + 4);
            const uint8_t* nj = names + le32(ej);
            if (lj > li && nj[li] == '/' && memcmp(nj, ni, li) == 0) {
                if (ei[6] == kTypeDir) return ifail(err, PkgError::DirNotEmpty, i, "diretorio nao vazio");
                return ifail(err, PkgError::BadName, i, "arquivo usado como diretorio");
            }
        }
    }

    uint64_t running = 0;
    for (uint32_t k = 0; k < cc; k++) {
        const uint8_t* ce = chunks + 48ull * k;
        const uint32_t comp = le32(ce + 8);
        if (comp < 1 || comp > kChunkSize + 1024) return ifail(err, PkgError::BadChunkSize, k, "tamanho comprimido");
        if (le64(ce) != running) return ifail(err, PkgError::BadOffset, k, "offset do chunk");
        running += comp;
    }
    if (running != data_size) return ifail(err, PkgError::BadOffset, 0, "dados nao batem com os chunks");
    return true;
}

}  // namespace

bool read_index(const Source& src, const PackageLayout& l, Index* out, PackageError* err) {
    memset(out, 0, sizeof *out);
    if (l.index_size < 16 || l.index_size > kMaxIndexBytes)
        return ifail(err, PkgError::LimitExceeded, 0, "tamanho do indice");
    uint8_t* buf = (uint8_t*)malloc(l.index_size);
    if (!buf) return ifail(err, PkgError::ReadFailed, 0, "memoria");
    if (!src.read(src.ctx, l.index_off, buf, l.index_size)) {
        free(buf);
        return ifail(err, PkgError::ReadFailed, 0, "leitura do indice");
    }
    const uint32_t fc = le32(buf), cc = le32(buf + 4);
    const uint64_t nsz = le64(buf + 8);
    if (fc > kMaxFiles || cc > kMaxChunks || nsz > kMaxNameBlock) {
        free(buf);
        return ifail(err, PkgError::LimitExceeded, 0, "contagens do indice");
    }
    if (16 + 48ull * fc + 48ull * cc + nsz != l.index_size) {
        free(buf);
        return ifail(err, PkgError::BadOffset, 0, "tamanho do indice");
    }
    const uint8_t* files = buf + 16;
    const uint8_t* chunks = files + 48ull * fc;
    const uint8_t* names = chunks + 48ull * cc;
    if (!check_index(files, chunks, names, fc, cc, nsz, l.data_size, err)) {
        free(buf);
        return false;
    }
    out->data = buf;
    out->file_count = fc;
    out->chunk_count = cc;
    out->names_size = uint32_t(nsz);
    out->files = files;
    out->chunks = chunks;
    out->names = names;
    return true;
}

void free_index(Index* ix) {
    free(ix->data);
    memset(ix, 0, sizeof *ix);
}

FileEntry file_entry(const Index& ix, uint32_t i) {
    const uint8_t* e = ix.files + 48ull * i;
    FileEntry f;
    f.name = ix.names + le32(e);
    f.name_len = le16(e + 4);
    f.type = e[6];
    f.mode = e[7];
    f.size = le64(e + 8);
    f.first_chunk = le32(e + 16);
    f.chunk_count = le32(e + 20);
    return f;
}

ChunkEntry chunk_entry(const Index& ix, uint32_t k) {
    const uint8_t* e = ix.chunks + 48ull * k;
    ChunkEntry c;
    c.offset = le64(e);
    c.comp_size = le32(e + 8);
    c.size = le32(e + 12);
    c.sha256 = e + 16;
    return c;
}
