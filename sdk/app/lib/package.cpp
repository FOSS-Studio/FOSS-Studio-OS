// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "package.h"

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
