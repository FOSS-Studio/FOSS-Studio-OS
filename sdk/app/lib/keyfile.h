// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Arquivo da chave secreta Ed25519, cifrado com senha (140 bytes):
//   0 magia "FSOAKEY\0" | 8 versao (1) | 12 memoria KiB | 16 passadas
//  20 sal (16) | 36 nonce (24) | 60 MAC (16) | 76 chave cifrada (64)
// Argon2id deriva a chave de cifra; XChaCha20-Poly1305 cifra. O MAC
// autentica os 60 primeiros bytes (cabecalho), alem da chave cifrada.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr size_t kKeyFileSize = 140;
constexpr uint32_t kKeyDefaultMemKiB = 65536;  // 64 MiB
constexpr uint32_t kKeyDefaultPasses = 3;
constexpr uint32_t kKeyMaxMemKiB = 1u << 20;   // 1 GiB
constexpr uint32_t kKeyMaxPasses = 100;
constexpr size_t kKeyMinPassword = 8;
constexpr size_t kKeyMaxPassword = 1024;

enum class KeyError : uint8_t {
    Ok = 0,
    BadFormat,               // magia, versao: nao e um arquivo de chave
    BadParams,               // memoria ou passadas fora do limite
    BadPassword,             // senha curta ou longa demais (so na criacao)
    WrongPasswordOrCorrupt,  // o MAC nao confere; os dois casos ficam juntos
    OutOfMemory,             // nao deu para reservar a memoria do Argon2
};

// seed, salt e nonce vem de bytes aleatorios do chamador. Devolve a chave
// publica e os 140 bytes do arquivo.
KeyError keyfile_create(uint8_t out[kKeyFileSize], uint8_t public_key[32],
                        const uint8_t seed[32], const uint8_t salt[16],
                        const uint8_t nonce[24], const uint8_t* pass, size_t pass_len,
                        uint32_t mem_kib, uint32_t passes);

// Confere o formato ANTES de gastar o Argon2. Em qualquer falha secret_out
// fica zerado.
KeyError keyfile_open(const uint8_t file[kKeyFileSize], const uint8_t* pass,
                      size_t pass_len, uint8_t secret_out[64]);
