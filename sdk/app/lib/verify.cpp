// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ordem (docs/formato-app.md): estrutura, manifesto, indice, conferencias
// cruzadas, assinatura. Nenhum chunk e lido ou descomprimido aqui.
#include "package.h"
#include "sha256.h"

#include <new>
#include <string.h>

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}

namespace {

bool vfail(PackageError* e, PkgError code, PkgRegion region, uint32_t index,
           const char* detail) {
    memset(e, 0, sizeof *e);
    e->code = code;
    e->region = region;
    e->index = index;
    size_t n = strlen(detail);
    if (n > sizeof e->detail - 1) n = sizeof e->detail - 1;
    memcpy(e->detail, detail, n);
    return false;
}

bool find_file(const Index& ix, const char* path, size_t len, FileEntry* out, uint32_t* idx) {
    for (uint32_t i = 0; i < ix.file_count; i++) {
        FileEntry f = file_entry(ix, i);
        if (f.name_len == len && memcmp(f.name, path, len) == 0) {
            *out = f;
            *idx = i;
            return true;
        }
    }
    return false;
}

bool cross_check(const Manifest& m, const Index& ix, PackageError* e) {
    FileEntry f;
    uint32_t i = 0;
    const size_t en = strlen(m.executable);
    if (!find_file(ix, m.executable, en, &f, &i) || f.type != kTypeFile)
        return vfail(e, PkgError::MissingExecutable, PkgRegion::Index, 0, "executable nao encontrado");
    if (f.mode != 1)
        return vfail(e, PkgError::ExecutableNotRunnable, PkgRegion::Index, i, "executable sem 0755");
    if (m.has_icon) {
        const size_t in = strlen(m.icon);
        if (in == en && memcmp(m.icon, m.executable, en) == 0)
            return vfail(e, PkgError::MissingIcon, PkgRegion::Index, i, "icon igual ao executable");
        if (!find_file(ix, m.icon, in, &f, &i) || f.type != kTypeFile)
            return vfail(e, PkgError::MissingIcon, PkgRegion::Index, 0, "icon nao encontrado");
    }
    return true;
}

// Assinatura: "FSA" || SHA-256(cabecalho || manifesto || indice), 35 bytes.
bool check_signature(const Source& src, VerifiedData* d, const uint8_t* manifest,
                     PackageError* e) {
    const PackageLayout& l = d->layout;
    uint8_t header[kHeaderSize];
    uint8_t blk[kSigBlockSize];
    if (!src.read(src.ctx, 0, header, sizeof header))
        return vfail(e, PkgError::ReadFailed, PkgRegion::Header, 0, "leitura do cabecalho");
    if (!src.read(src.ctx, l.sig_off, blk, sizeof blk))
        return vfail(e, PkgError::ReadFailed, PkgRegion::Signature, 0, "leitura da assinatura");

    Sha256 h;
    h.init();
    h.update(header, sizeof header);
    h.update(manifest, l.manifest_size);
    h.update(d->index.data, l.index_size);
    uint8_t msg[35];
    memcpy(msg, "FSA", 3);
    h.finish(msg + 3);

    // Monocypher: 0 = assinatura valida; qualquer outro valor = invalida.
    if (crypto_ed25519_check(blk + 32, blk, msg, sizeof msg) != 0)
        return vfail(e, PkgError::BadSignature, PkgRegion::Signature, 0, "assinatura invalida");
    memcpy(d->public_key, blk, 32);
    return true;
}

bool verify_data(const Source& src, VerifiedData* d, PackageError* err) {
    memset(d, 0, sizeof *d);
    d->src = src;
    if (!read_layout(src, &d->layout, err)) return false;
    const PackageLayout& l = d->layout;

    uint8_t mbuf[kMaxManifestBytes];
    if (!src.read(src.ctx, l.manifest_off, mbuf, l.manifest_size))
        return vfail(err, PkgError::ReadFailed, PkgRegion::Manifest, 0, "leitura do manifesto");
    ParseError pe;
    if (!parse_manifest(mbuf, l.manifest_size, &d->manifest, &pe)) {
        vfail(err, PkgError::BadManifest, PkgRegion::Manifest, pe.line, "manifesto invalido");
        err->manifest = pe;
        return false;
    }

    if (!read_index(src, l, &d->index, err)) return false;
    if (!cross_check(d->manifest, d->index, err) || !check_signature(src, d, mbuf, err)) {
        free_index(&d->index);
        return false;
    }
    // Copia so depois da assinatura: quem grava o manifesto grava o que foi assinado.
    memcpy(d->manifest_raw, mbuf, l.manifest_size);
    return true;
}

}  // namespace

VerifiedPackage* verify_package(const Source& src, PackageError* err) {
    VerifiedPackage* vp = new (std::nothrow) VerifiedPackage();
    if (!vp) {
        vfail(err, PkgError::ReadFailed, PkgRegion::Header, 0, "memoria");
        return nullptr;
    }
    if (!verify_data(src, &vp->d_, err)) {
        delete vp;
        return nullptr;
    }
    return vp;
}

void free_verified(VerifiedPackage* vp) {
    if (!vp) return;
    free_index(&vp->d_.index);
    delete vp;
}
