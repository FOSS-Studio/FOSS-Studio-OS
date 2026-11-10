// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "keyfile.h"

#include <stdlib.h>
#include <string.h>

extern "C" {
#include "monocypher.h"
#include "monocypher-ed25519.h"
}

namespace {

const uint8_t kMagic[8] = {'F', 'S', 'O', 'A', 'K', 'E', 'Y', 0};
constexpr size_t kAdSize = 60;

void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}

uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) |
           (uint32_t(p[3]) << 24);
}

bool params_ok(uint32_t mem, uint32_t passes) {
    return mem >= 8 && mem <= kKeyMaxMemKiB && passes >= 1 && passes <= kKeyMaxPasses;
}

// Argon2id, 1 faixa; 1 bloco = 1 KiB. false se faltar memoria.
bool derive(uint8_t key[32], const uint8_t* pass, size_t n, const uint8_t salt[16],
            uint32_t mem, uint32_t passes) {
    const size_t bytes = size_t(mem) * 1024;
    void* work = malloc(bytes);
    if (!work) return false;
    crypto_argon2_config cfg = {CRYPTO_ARGON2_ID, mem, passes, 1};
    crypto_argon2_inputs in = {pass, salt, uint32_t(n), 16};
    crypto_argon2(key, 32, work, cfg, in, crypto_argon2_no_extras);
    crypto_wipe(work, bytes);
    free(work);
    return true;
}

}  // namespace

KeyError keyfile_create(uint8_t out[kKeyFileSize], uint8_t public_key[32],
                        const uint8_t seed[32], const uint8_t salt[16],
                        const uint8_t nonce[24], const uint8_t* pass, size_t pass_len,
                        uint32_t mem_kib, uint32_t passes) {
    if (!params_ok(mem_kib, passes)) return KeyError::BadParams;
    if (pass_len < kKeyMinPassword || pass_len > kKeyMaxPassword) return KeyError::BadPassword;

    uint8_t s[32], secret[64], key[32];
    memcpy(s, seed, 32);  // o Monocypher apaga a semente que recebe
    crypto_ed25519_key_pair(secret, public_key, s);

    memcpy(out, kMagic, 8);
    put32(out + 8, 1);
    put32(out + 12, mem_kib);
    put32(out + 16, passes);
    memcpy(out + 20, salt, 16);
    memcpy(out + 36, nonce, 24);

    if (!derive(key, pass, pass_len, salt, mem_kib, passes)) {
        crypto_wipe(secret, sizeof secret);
        return KeyError::OutOfMemory;
    }
    crypto_aead_lock(out + 76, out + 60, key, nonce, out, kAdSize, secret, sizeof secret);
    crypto_wipe(key, sizeof key);
    crypto_wipe(secret, sizeof secret);
    return KeyError::Ok;
}

KeyError keyfile_open(const uint8_t file[kKeyFileSize], const uint8_t* pass,
                      size_t pass_len, uint8_t secret_out[64]) {
    memset(secret_out, 0, 64);
    if (memcmp(file, kMagic, 8) != 0 || get32(file + 8) != 1) return KeyError::BadFormat;
    const uint32_t mem = get32(file + 12), passes = get32(file + 16);
    if (!params_ok(mem, passes)) return KeyError::BadParams;
    if (pass_len > kKeyMaxPassword) return KeyError::WrongPasswordOrCorrupt;

    uint8_t key[32], plain[64];
    if (!derive(key, pass, pass_len, file + 20, mem, passes)) return KeyError::OutOfMemory;
    // Monocypher: 0 = autentico; qualquer outro valor = recusado.
    const int rc = crypto_aead_unlock(plain, file + 60, key, file + 36, file, kAdSize,
                                      file + 76, 64);
    crypto_wipe(key, sizeof key);
    if (rc != 0) {
        crypto_wipe(plain, sizeof plain);
        return KeyError::WrongPasswordOrCorrupt;
    }
    memcpy(secret_out, plain, 64);
    crypto_wipe(plain, sizeof plain);
    return KeyError::Ok;
}
