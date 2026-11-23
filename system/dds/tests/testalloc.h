// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Alocador de buffers dos testes: so conta, e pode ser forcado a falhar.
#pragma once
#include "core.h"

#include <string.h>

class TestAlloc : public BufferAllocator {
public:
    TestAlloc() { reset(); }
    void reset() {
        next_ = 1; live_ = 0; doubles_ = 0; fail_after_ = -1; last_bytes_ = 0;
        memset(alive_, 0, sizeof alive_);
    }
    uint64_t alloc(uint64_t bytes) override {
        if (fail_after_ == 0) return 0;
        if (fail_after_ > 0) fail_after_--;
        if (next_ >= kMax) return 0;
        const uint64_t h = next_++;
        alive_[h] = true;
        live_++;
        last_bytes_ = bytes;
        return h;
    }
    void release(uint64_t h) override {
        if (h == 0 || h >= kMax || !alive_[h]) { doubles_++; return; }
        alive_[h] = false;
        live_--;
    }
    void fail_after(int n) { fail_after_ = n; }  // n alocacoes passam, a seguinte falha
    long live() const { return live_; }
    long doubles() const { return doubles_; }
    uint64_t last_bytes() const { return last_bytes_; }

private:
    static constexpr uint64_t kMax = 1u << 20;
    bool alive_[kMax];
    uint64_t next_;
    long live_, doubles_;
    int fail_after_;
    uint64_t last_bytes_;
};
