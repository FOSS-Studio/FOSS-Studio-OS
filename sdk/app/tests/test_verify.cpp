// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "package.h"

#include <stdio.h>
#include <string.h>

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}
#include "sha256.h"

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

static uint8_t pkg[8192];
static uint64_t total, sig_at, idx_off;
static uint8_t g_pub[32], g_sec[64];
static char man[1024];

static void p16(size_t o, uint32_t v) { pkg[o] = uint8_t(v); pkg[o + 1] = uint8_t(v >> 8); }
static void p32(size_t o, uint32_t v) { for (int i = 0; i < 4; i++) pkg[o + i] = uint8_t(v >> (8 * i)); }
static void p64(size_t o, uint64_t v) { for (int i = 0; i < 8; i++) pkg[o + i] = uint8_t(v >> (8 * i)); }

struct F {
    const char* name;
    int type;
    int mode;
};

static const char* mk(const char* exec, const char* icon) {
    strcpy(man,
           "format = 1\nid = \"br.exemplo.app\"\nname = \"Calculator\"\n"
           "version = \"1.0.0\"\narchitecture = \"aarch64\"\ntype = \"app\"\n"
           "api_min = 1\napi_target = 1\ncategory = \"tools\"\nexecutable = \"");
    strcat(man, exec);
    strcat(man, "\"\n");
    if (icon) {
        strcat(man, "icon = \"");
        strcat(man, icon);
        strcat(man, "\"\n");
    }
    strcat(man, "license = \"MIT\"\n");
    return man;
}

// Pacote sem chunks (arquivos de tamanho 0), assinado com g_sec.
static void build(const char* manifest, const F* f, int n) {
    const size_t m = strlen(manifest);
    uint32_t names = 0;
    for (int i = 0; i < n; i++) names += uint32_t(strlen(f[i].name));
    const uint32_t isz = 16 + 48 * n + names;
    idx_off = 64 + m;
    sig_at = idx_off + isz;
    total = sig_at + 96 + 64;

    memset(pkg, 0, sizeof pkg);
    memcpy(pkg, "FSOAPPKG", 8);
    p32(8, 1);
    p64(16, total);
    p64(24, 64);
    p32(32, uint32_t(m));
    p32(36, isz);
    p64(40, idx_off);
    p64(48, sig_at);
    p64(total - 64, sig_at);
    p64(total - 64 + 8, 96);
    memcpy(pkg + total - 8, "FSOAPPKG", 8);
    memcpy(pkg + 64, manifest, m);

    p32(idx_off, n);
    p32(idx_off + 4, 0);
    p64(idx_off + 8, names);
    uint32_t no = 0;
    for (int i = 0; i < n; i++) {
        const size_t e = idx_off + 16 + 48 * i;
        const size_t len = strlen(f[i].name);
        p32(e, no);
        p16(e + 4, uint32_t(len));
        pkg[e + 6] = uint8_t(f[i].type);
        pkg[e + 7] = uint8_t(f[i].mode);
        memcpy(pkg + idx_off + 16 + 48 * n + no, f[i].name, len);
        no += uint32_t(len);
    }

    Sha256 h;
    h.init();
    h.update(pkg, sig_at);  // cabecalho + manifesto + indice, colados
    uint8_t msg[35];
    memcpy(msg, "FSA", 3);
    h.finish(msg + 3);
    memcpy(pkg + sig_at, g_pub, 32);
    crypto_ed25519_sign(pkg + sig_at + 32, g_sec, msg, sizeof msg);
}

static VerifiedPackage* verify(PackageError* e) {
    Mem m{pkg, sizeof pkg};
    Source s{mem_read, &m, total};
    memset(e, 0, sizeof *e);
    return verify_package(s, e);
}

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static void good(const char* name) {
    PackageError e;
    VerifiedPackage* vp = verify(&e);
    if (vp) {
        printf("ok %s\n", name);
        free_verified(vp);
    } else {
        printf("FALHOU %s: codigo=%d regiao=%d (%s)\n", name, int(e.code), int(e.region), e.detail);
        failures++;
    }
}

static void bad(const char* name, PkgError code) {
    PackageError e;
    VerifiedPackage* vp = verify(&e);
    if (!vp && e.code == code) {
        printf("ok %s\n", name);
    } else {
        printf("FALHOU %s: aceito=%d codigo=%d regiao=%d (%s)\n", name, vp != nullptr,
               int(e.code), int(e.region), e.detail);
        failures++;
    }
    free_verified(vp);
}

static const F kBase[] = {{"bin/calc", 0, 1}, {"icon.png", 0, 0}};

int main() {
    uint8_t seed[32];
    for (int i = 0; i < 32; i++) seed[i] = uint8_t(i + 1);
    crypto_ed25519_key_pair(g_sec, g_pub, seed);

    // O sinal do Monocypher: valida = 0, adulterada != 0.
    {
        uint8_t msg[35], sig[64];
        for (int i = 0; i < 35; i++) msg[i] = uint8_t(i * 3);
        crypto_ed25519_sign(sig, g_sec, msg, sizeof msg);
        check("monocypher-valida-e-zero", crypto_ed25519_check(sig, g_pub, msg, sizeof msg) == 0);
        msg[7] ^= 1;
        check("monocypher-mensagem-adulterada", crypto_ed25519_check(sig, g_pub, msg, sizeof msg) != 0);
        msg[7] ^= 1;
        sig[10] ^= 1;
        check("monocypher-assinatura-adulterada", crypto_ed25519_check(sig, g_pub, msg, sizeof msg) != 0);
    }

    // valido
    build(mk("bin/calc", "icon.png"), kBase, 2);
    good("valido");
    {
        PackageError e;
        VerifiedPackage* vp = verify(&e);
        check("acessores", vp && strcmp(vp->manifest().name, "Calculator") == 0 &&
                               memcmp(vp->public_key(), g_pub, 32) == 0 &&
                               vp->index().file_count == 2 && vp->layout().file_size == total);
        free_verified(vp);
    }
    {
        // os bytes do manifesto que o instalador grava sao os assinados, byte a byte
        PackageError e;
        VerifiedPackage* vp = verify(&e);
        const size_t ml = strlen(man);
        check("bytes-do-manifesto", vp && vp->layout().manifest_size == ml &&
                                        memcmp(vp->manifest_bytes(), man, ml) == 0 &&
                                        memcmp(vp->manifest_bytes(), pkg + 64, ml) == 0);
        free_verified(vp);
    }
    { static const F f[] = {{"bin/calc", 0, 1}}; build(mk("bin/calc", nullptr), f, 1); good("sem-icon"); }

    // adulteracao depois de assinar: tudo vira BadSignature
    build(mk("bin/calc", "icon.png"), kBase, 2);
    pkg[64 + (strstr(man, "Calculator") - man) + 9] = 'x';
    bad("manifesto-adulterado", PkgError::BadSignature);
    build(mk("bin/calc", "icon.png"), kBase, 2);
    pkg[idx_off + 16 + 48 * 1 + 7] ^= 1;  // modo do icon.png: 0 -> 1 (ainda valido)
    bad("indice-adulterado", PkgError::BadSignature);
    build(mk("bin/calc", "icon.png"), kBase, 2);
    pkg[sig_at] ^= 1;
    bad("chave-publica-adulterada", PkgError::BadSignature);
    build(mk("bin/calc", "icon.png"), kBase, 2);
    pkg[sig_at + 40] ^= 1;
    bad("assinatura-adulterada", PkgError::BadSignature);

    // conferencias cruzadas
    build(mk("bin/outro", "icon.png"), kBase, 2);
    bad("executable-ausente", PkgError::MissingExecutable);
    { static const F f[] = {{"bin/calc", 0, 0}, {"icon.png", 0, 0}};
      build(mk("bin/calc", "icon.png"), f, 2); bad("executable-sem-0755", PkgError::ExecutableNotRunnable); }
    { static const F f[] = {{"bin", 1, 1}, {"icon.png", 0, 0}};
      build(mk("bin", "icon.png"), f, 2); bad("executable-e-diretorio", PkgError::MissingExecutable); }
    build(mk("bin/calc", "outro.png"), kBase, 2);
    bad("icon-ausente", PkgError::MissingIcon);
    build(mk("bin/calc", "bin/calc"), kBase, 2);
    bad("icon-igual-ao-executable", PkgError::MissingIcon);
    { static const F f[] = {{"bin/calc", 0, 1}, {"icons", 1, 1}};
      build(mk("bin/calc", "icons"), f, 2); bad("icon-e-diretorio", PkgError::MissingIcon); }

    // manifesto invalido: o ParseError vem aninhado
    build(mk("bin/calc", "icon.png"), kBase, 2);
    man[9] = '2';  // "format = 2"
    build(man, kBase, 2);
    {
        PackageError e;
        VerifiedPackage* vp = verify(&e);
        check("manifesto-invalido", !vp && e.code == PkgError::BadManifest &&
                                        e.region == PkgRegion::Manifest &&
                                        e.manifest.code == ErrorCode::BadValue && e.manifest.line == 1);
        free_verified(vp);
    }

    // estrutura continua sendo recusada antes de tudo
    build(mk("bin/calc", "icon.png"), kBase, 2);
    pkg[total - 1] ^= 1;
    bad("rodape-magia", PkgError::BadMagic);

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
