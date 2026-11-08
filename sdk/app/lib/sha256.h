// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// SHA-256 (FIPS 180-4). Nao falha: so calcula sobre os bytes recebidos.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct Sha256 {
    void init();
    void update(const uint8_t* data, size_t size);
    void finish(uint8_t out[32]);

private:
    void block(const uint8_t* p);
    uint32_t state_[8];
    uint8_t buffer_[64];
    uint64_t total_;  // bytes recebidos ate agora
    size_t used_;     // bytes pendentes em buffer_
};

// Atalho: init + update + finish.
void sha256(const uint8_t* data, size_t size, uint8_t out[32]);
