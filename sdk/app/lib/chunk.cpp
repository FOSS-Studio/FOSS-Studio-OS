// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Leitura de chunks. So aceita VerifiedPackage: o zstd nunca roda em pacote
// sem assinatura valida.
#include "package.h"
#include "sha256.h"
#include "zstd.h"

#include <string.h>

namespace {

bool cfail(PackageError* e, PkgError code, uint32_t index, const char* detail) {
    memset(e, 0, sizeof *e);
    e->code = code;
    e->region = PkgRegion::Chunk;
    e->index = index;
    size_t n = strlen(detail);
    if (n > sizeof e->detail - 1) n = sizeof e->detail - 1;
    memcpy(e->detail, detail, n);
    return false;
}

}  // namespace

bool read_chunk(const VerifiedPackage& vp, uint32_t k, uint8_t* out, uint32_t* n,
                PackageError* err) {
    *n = 0;
    const Index& ix = vp.index();
    if (k >= ix.chunk_count) return cfail(err, PkgError::LimitExceeded, k, "chunk fora da tabela");
    const ChunkEntry c = chunk_entry(ix, k);
    const PackageLayout& l = vp.layout();

    uint8_t comp[kChunkSize + 1024];
    if (c.comp_size < 1 || c.comp_size > sizeof comp || c.size < 1 || c.size > kChunkSize)
        return cfail(err, PkgError::BadChunkSize, k, "tamanho do chunk");
    if (c.offset > l.data_size || c.comp_size > l.data_size - c.offset)
        return cfail(err, PkgError::BadOffset, k, "chunk fora dos dados");
    const Source& src = vp.source();
    if (!src.read(src.ctx, l.data_off + c.offset, comp, c.comp_size))
        return cfail(err, PkgError::ReadFailed, k, "leitura do chunk");

    // Exatamente um quadro, sem sobra.
    const size_t frame = ZSTD_findFrameCompressedSize(comp, c.comp_size);
    if (ZSTD_isError(frame) || frame != c.comp_size)
        return cfail(err, PkgError::ChunkDecompressFailed, k, "quadro invalido ou com sobra");

    // O quadro precisa declarar o tamanho, igual ao do indice.
    const unsigned long long declared = ZSTD_getFrameContentSize(comp, c.comp_size);
    if (declared == ZSTD_CONTENTSIZE_UNKNOWN || declared == ZSTD_CONTENTSIZE_ERROR ||
        declared != c.size)
        return cfail(err, PkgError::ChunkSizeMismatch, k, "tamanho declarado no quadro");

    // Teto de saida fixo em 64 KiB, independente do que o quadro diga.
    const size_t got = ZSTD_decompress(out, kChunkSize, comp, c.comp_size);
    if (ZSTD_isError(got)) {
        memset(out, 0, kChunkSize);
        return cfail(err, PkgError::ChunkDecompressFailed, k, "zstd recusou o quadro");
    }
    if (got != c.size) {
        memset(out, 0, kChunkSize);
        return cfail(err, PkgError::ChunkSizeMismatch, k, "tamanho descomprimido");
    }

    uint8_t h[32];
    sha256(out, got, h);
    if (memcmp(h, c.sha256, 32) != 0) {
        memset(out, 0, kChunkSize);
        return cfail(err, PkgError::ChunkHashMismatch, k, "SHA-256 do chunk");
    }
    *n = uint32_t(got);
    return true;
}

bool read_file(const VerifiedPackage& vp, uint32_t i, ChunkSink sink, void* ctx,
               PackageError* err) {
    const Index& ix = vp.index();
    if (i >= ix.file_count) return cfail(err, PkgError::LimitExceeded, i, "arquivo fora da tabela");
    const FileEntry f = file_entry(ix, i);
    uint8_t buf[kChunkSize];
    for (uint32_t j = 0; j < f.chunk_count; j++) {
        uint32_t n = 0;
        if (!read_chunk(vp, f.first_chunk + j, buf, &n, err)) return false;
        if (!sink(ctx, buf, n)) return cfail(err, PkgError::SinkFailed, f.first_chunk + j, "destino recusou");
    }
    return true;
}
