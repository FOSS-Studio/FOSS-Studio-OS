// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "keyfile.h"

#include <stdio.h>
#include <string.h>

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}

static int failures = 0;

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const uint8_t* PW = (const uint8_t*)"correct horse";
static const size_t PWN = 13;
static uint8_t seed[32], salt[16], nonce[24];

static bool all_zero(const uint8_t* p, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (p[i]) return false;
    return true;
}

static KeyError open_mut(const uint8_t* good, size_t off, uint8_t xor_) {
    uint8_t f[kKeyFileSize], s[64];
    memcpy(f, good, sizeof f);
    f[off] ^= xor_;
    memset(s, 0xAA, sizeof s);
    KeyError e = keyfile_open(f, PW, PWN, s);
    if (e != KeyError::Ok && !all_zero(s, 64)) return KeyError::Ok;  // vazou: forca falha
    return e;
}

static KeyError open_params(const uint8_t* good, uint32_t mem, uint32_t passes) {
    uint8_t f[kKeyFileSize], s[64];
    memcpy(f, good, sizeof f);
    for (int i = 0; i < 4; i++) {
        f[12 + i] = uint8_t(mem >> (8 * i));
        f[16 + i] = uint8_t(passes >> (8 * i));
    }
    return keyfile_open(f, PW, PWN, s);
}

int main() {
    for (int i = 0; i < 32; i++) seed[i] = uint8_t(i + 1);
    for (int i = 0; i < 16; i++) salt[i] = uint8_t(0x10 + i);
    for (int i = 0; i < 24; i++) nonce[i] = uint8_t(0x40 + i);

    static_assert(kKeyDefaultMemKiB == 65536 && kKeyDefaultPasses == 3, "padroes do doc");
    static_assert(kKeyFileSize == 140, "tamanho do arquivo");
    check("padroes-de-producao", true);

    uint8_t f[kKeyFileSize], pub[32];
    KeyError e = keyfile_create(f, pub, seed, salt, nonce, PW, PWN, 64, 2);
    check("cria", e == KeyError::Ok);

    check("magia", memcmp(f, "FSOAKEY\0", 8) == 0);
    check("campos", f[8] == 1 && f[9] == 0 && f[12] == 64 && f[13] == 0 && f[16] == 2 &&
                        memcmp(f + 20, salt, 16) == 0 && memcmp(f + 36, nonce, 24) == 0);

    uint8_t exp_sec[64], exp_pub[32], s2[32];
    memcpy(s2, seed, 32);
    crypto_ed25519_key_pair(exp_sec, exp_pub, s2);
    check("publica-confere", memcmp(pub, exp_pub, 32) == 0);
    uint8_t sec[64];
    check("abre", keyfile_open(f, PW, PWN, sec) == KeyError::Ok);
    check("segredo-confere", memcmp(sec, exp_sec, 64) == 0);
    check("cifrado-nao-e-o-segredo", memcmp(f + 76, exp_sec, 64) != 0);

    {
        uint8_t msg[35], sig[64];
        for (int i = 0; i < 35; i++) msg[i] = uint8_t(i);
        crypto_ed25519_sign(sig, sec, msg, sizeof msg);
        check("assina-e-confere", crypto_ed25519_check(sig, pub, msg, sizeof msg) == 0);
    }

    {
        uint8_t g[kKeyFileSize], p[32];
        keyfile_create(g, p, seed, salt, nonce, PW, PWN, 64, 2);
        check("mesmas-entradas-mesmo-arquivo", memcmp(f, g, sizeof f) == 0);
        keyfile_create(g, p, seed, salt, nonce, (const uint8_t*)"correct horsf", 13, 64, 2);
        check("outra-senha-outro-cifrado", memcmp(f + 76, g + 76, 64) != 0);
    }

    {
        uint8_t s[64];
        memset(s, 0xAA, sizeof s);
        check("senha-errada", keyfile_open(f, (const uint8_t*)"correct horsf", 13, s) ==
                                  KeyError::WrongPasswordOrCorrupt);
        check("senha-errada-zera-saida", all_zero(s, 64));
        memset(s, 0xAA, sizeof s);
        check("senha-vazia", keyfile_open(f, PW, 0, s) == KeyError::WrongPasswordOrCorrupt);
        static uint8_t big[1025];
        check("senha-1025-na-abertura",
              keyfile_open(f, big, sizeof big, s) == KeyError::WrongPasswordOrCorrupt);
    }

    check("magia-adulterada", open_mut(f, 0, 1) == KeyError::BadFormat);
    check("versao-0", open_mut(f, 8, 1) == KeyError::BadFormat);
    check("memoria-7", open_params(f, 7, 2) == KeyError::BadParams);
    check("memoria-acima-de-1gib", open_params(f, kKeyMaxMemKiB + 1, 2) == KeyError::BadParams);
    check("passadas-0", open_params(f, 64, 0) == KeyError::BadParams);
    check("passadas-101", open_params(f, 64, 101) == KeyError::BadParams);

    check("memoria-alterada-valida", open_mut(f, 12, 1) == KeyError::WrongPasswordOrCorrupt);
    check("passadas-alteradas-validas", open_mut(f, 16, 1) == KeyError::WrongPasswordOrCorrupt);
    check("sal-alterado", open_mut(f, 20, 1) == KeyError::WrongPasswordOrCorrupt);
    check("nonce-alterado", open_mut(f, 36, 1) == KeyError::WrongPasswordOrCorrupt);
    check("mac-alterado", open_mut(f, 60, 1) == KeyError::WrongPasswordOrCorrupt);
    check("cifrado-alterado-inicio", open_mut(f, 76, 1) == KeyError::WrongPasswordOrCorrupt);
    check("cifrado-alterado-fim", open_mut(f, 139, 0x80) == KeyError::WrongPasswordOrCorrupt);

    {
        uint8_t g[kKeyFileSize], p[32];
        check("senha-7-bytes", keyfile_create(g, p, seed, salt, nonce, PW, 7, 64, 2) ==
                                   KeyError::BadPassword);
        check("senha-8-bytes", keyfile_create(g, p, seed, salt, nonce, PW, 8, 64, 2) ==
                                   KeyError::Ok);
        static uint8_t big[1025];
        check("senha-1025-bytes", keyfile_create(g, p, seed, salt, nonce, big, 1025, 64, 2) ==
                                      KeyError::BadPassword);
        check("cria-memoria-7", keyfile_create(g, p, seed, salt, nonce, PW, PWN, 7, 2) ==
                                    KeyError::BadParams);
        check("cria-passadas-0", keyfile_create(g, p, seed, salt, nonce, PW, PWN, 64, 0) ==
                                     KeyError::BadParams);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
