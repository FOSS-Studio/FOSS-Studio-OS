// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Alocador de buffers que tambem deixa o DDS ler e escrever neles (compositor, snapshot).
#pragma once
#include "core.h"
#include "memfd_alloc.h"

class MappedAllocator : public BufferAllocator {
public:
    // Memoria do buffer, ou nullptr se o handle nao esta vivo (liberado ou nunca existiu).
    virtual uint8_t* ptr_of(uint64_t handle) = 0;
    virtual uint64_t size_of(uint64_t handle) = 0;  // 0 se nao esta vivo
};

// Producao: memfd (MemfdAllocator) mapeado MAP_SHARED leitura e escrita no DDS. O handle e o do
// MemfdAllocator (fd + 1), entao Server continua duplicando o fd com MemfdAllocator::fd_of.
// Os selos do memfd impedem o app de encolher o arquivo e o DDS de levar SIGBUS.
class MmapAllocator : public MappedAllocator {
public:
    MmapAllocator();
    uint64_t alloc(uint64_t bytes) override;
    void release(uint64_t handle) override;
    uint8_t* ptr_of(uint64_t handle) override;
    uint64_t size_of(uint64_t handle) override;
    long live() const { return inner_.live(); }

private:
    static constexpr uint64_t kMaxHandle = 16384;
    struct Map {
        void* p;
        uint64_t len;
    };
    MemfdAllocator inner_;
    Map m_[kMaxHandle];
};
