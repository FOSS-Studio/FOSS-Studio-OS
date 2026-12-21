// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O unico lugar que fala com o zstd: um quadro por chunk, conferido antes de descomprimir.
#include "package.h"
#include "zstd.h"

#include <string.h>

PkgError decode_frame(const uint8_t* comp, uint32_t comp_size, uint32_t size, uint8_t* out) {
    if (comp_size < 1 || size < 1 || size > kChunkSize) return PkgError::BadChunkSize;
    // Exatamente um quadro, sem sobra.
    const size_t frame = ZSTD_findFrameCompressedSize(comp, comp_size);
    if (ZSTD_isError(frame) || frame != comp_size) return PkgError::ChunkDecompressFailed;
    // O quadro precisa declarar o tamanho, igual ao do indice.
    const unsigned long long declared = ZSTD_getFrameContentSize(comp, comp_size);
    if (declared == ZSTD_CONTENTSIZE_UNKNOWN || declared == ZSTD_CONTENTSIZE_ERROR || declared != size)
        return PkgError::ChunkSizeMismatch;
    // Teto de saida fixo em 64 KiB, independente do que o quadro diga.
    const size_t got = ZSTD_decompress(out, kChunkSize, comp, comp_size);
    if (ZSTD_isError(got)) {
        memset(out, 0, kChunkSize);
        return PkgError::ChunkDecompressFailed;
    }
    if (got != size) {
        memset(out, 0, kChunkSize);
        return PkgError::ChunkSizeMismatch;
    }
    return PkgError::Ok;
}

namespace {
PkgError local_decode(void* ctx, uint64_t file_off, uint32_t comp_size, uint32_t size, uint8_t* out) {
    const Source& src = *static_cast<LocalDecoderState*>(ctx)->src;
    uint8_t comp[kChunkSize + 1024];
    if (comp_size > sizeof comp) return PkgError::BadChunkSize;
    if (!src.read(src.ctx, file_off, comp, comp_size)) return PkgError::ReadFailed;
    return decode_frame(comp, comp_size, size, out);
}
}  // namespace

FrameDecoder local_decoder(LocalDecoderState* holder, const Source* src) {
    holder->src = src;
    return FrameDecoder{local_decode, holder};
}

bool read_chunk(const VerifiedPackage& vp, uint32_t k, uint8_t* out, uint32_t* n, PackageError* err) {
    LocalDecoderState st;
    return read_chunk_with(vp, local_decoder(&st, &vp.source()), k, out, n, err);
}

bool read_file(const VerifiedPackage& vp, uint32_t i, ChunkSink sink, void* ctx, PackageError* err) {
    LocalDecoderState st;
    return read_file_with(vp, local_decoder(&st, &vp.source()), i, sink, ctx, err);
}
