// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// BufferAllocator de producao: memfd com selos SHRINK|GROW|SEAL (valor 7).
// O handle e fd+1 (0 = falha).
#pragma once
#include "core.h"

class MemfdAllocator : public BufferAllocator {
public:
    MemfdAllocator() : live_(0) {}
    uint64_t alloc(uint64_t bytes) override;
    void release(uint64_t handle) override;
    static int fd_of(uint64_t handle) { return int(handle) - 1; }
    long live() const { return live_; }

private:
    long live_;
};
