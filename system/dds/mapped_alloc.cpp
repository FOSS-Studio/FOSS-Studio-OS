// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "mapped_alloc.h"

#include <string.h>
#include <sys/mman.h>

MmapAllocator::MmapAllocator() { memset(m_, 0, sizeof m_); }

uint64_t MmapAllocator::alloc(uint64_t bytes) {
    const uint64_t h = inner_.alloc(bytes);
    if (h == 0) return 0;
    void* p = h < kMaxHandle ? mmap(nullptr, size_t(bytes), PROT_READ | PROT_WRITE, MAP_SHARED, MemfdAllocator::fd_of(h), 0) : MAP_FAILED;
    if (p == MAP_FAILED) {
        inner_.release(h);
        return 0;
    }
    m_[h].p = p;
    m_[h].len = bytes;
    return h;
}

void MmapAllocator::release(uint64_t handle) {
    if (handle == 0 || handle >= kMaxHandle || !m_[handle].p) return;
    munmap(m_[handle].p, size_t(m_[handle].len));
    m_[handle].p = nullptr;
    m_[handle].len = 0;
    inner_.release(handle);
}

uint8_t* MmapAllocator::ptr_of(uint64_t handle) {
    return handle > 0 && handle < kMaxHandle ? static_cast<uint8_t*>(m_[handle].p) : nullptr;
}

uint64_t MmapAllocator::size_of(uint64_t handle) {
    return handle > 0 && handle < kMaxHandle && m_[handle].p ? m_[handle].len : 0;
}
