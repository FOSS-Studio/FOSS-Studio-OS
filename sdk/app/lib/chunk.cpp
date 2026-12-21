// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Leitura de chunks. So aceita VerifiedPackage: nenhum byte de chunk e usado sem conferir
// tamanho e SHA-256 contra o indice assinado, venha de onde vier o decodificador. Sem zstd
// aqui (esta em frame.cpp): quem quiser decodificar em outro processo nao precisa linkar o zstd.
#include "package.h"
#include "sha256.h"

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

const char* why(PkgError c) {
    switch (c) {
        case PkgError::ReadFailed: return "leitura do chunk";
        case PkgError::ChunkSizeMismatch: return "tamanho do quadro ou descomprimido";
        case PkgError::ChunkDecompressFailed: return "quadro invalido, com sobra ou recusado pelo zstd";
        default: return "decodificador recusou";
    }
}

}  // namespace

bool read_chunk_with(const VerifiedPackage& vp, const FrameDecoder& dec, uint32_t k, uint8_t* out,
                     uint32_t* n, PackageError* err) {
    *n = 0;
    const Index& ix = vp.index();
    if (k >= ix.chunk_count) return cfail(err, PkgError::LimitExceeded, k, "chunk fora da tabela");
    const ChunkEntry c = chunk_entry(ix, k);
    const PackageLayout& l = vp.layout();

    if (c.comp_size < 1 || c.comp_size > kChunkSize + 1024 || c.size < 1 || c.size > kChunkSize)
        return cfail(err, PkgError::BadChunkSize, k, "tamanho do chunk");
    if (c.offset > l.data_size || c.comp_size > l.data_size - c.offset)
        return cfail(err, PkgError::BadOffset, k, "chunk fora dos dados");

    const PkgError d = dec.decode(dec.ctx, l.data_off + c.offset, c.comp_size, c.size, out);
    if (d != PkgError::Ok) {
        memset(out, 0, kChunkSize);
        return cfail(err, d, k, why(d));
    }

    uint8_t h[32];
    sha256(out, c.size, h);
    if (memcmp(h, c.sha256, 32) != 0) {
        memset(out, 0, kChunkSize);
        return cfail(err, PkgError::ChunkHashMismatch, k, "SHA-256 do chunk");
    }
    *n = c.size;
    return true;
}

bool read_file_with(const VerifiedPackage& vp, const FrameDecoder& dec, uint32_t i, ChunkSink sink,
                    void* ctx, PackageError* err) {
    const Index& ix = vp.index();
    if (i >= ix.file_count) return cfail(err, PkgError::LimitExceeded, i, "arquivo fora da tabela");
    const FileEntry f = file_entry(ix, i);
    uint8_t buf[kChunkSize];
    for (uint32_t j = 0; j < f.chunk_count; j++) {
        uint32_t n = 0;
        if (!read_chunk_with(vp, dec, f.first_chunk + j, buf, &n, err)) return false;
        if (!sink(ctx, buf, n)) return cfail(err, PkgError::SinkFailed, f.first_chunk + j, "destino recusou");
    }
    return true;
}
