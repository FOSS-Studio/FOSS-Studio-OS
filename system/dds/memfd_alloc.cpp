// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "memfd_alloc.h"

#include <errno.h>
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {
constexpr unsigned kMfdCloexec = 1, kMfdAllowSealing = 2, kMfdNoexecSeal = 8;  // 8: kernel 6.3 em diante
constexpr int kFAddSeals = 1033;
constexpr int kSealSeal = 1, kSealShrink = 2, kSealGrow = 4;
constexpr uint64_t kMaxBuffer = 128ull << 20;  // um buffer de tela cheia 8K ainda cabe
}  // namespace

uint64_t MemfdAllocator::alloc(uint64_t bytes) {
    if (bytes == 0 || bytes > kMaxBuffer) return 0;
    // Sem exec e com o selo: o kernel novo reclama de memfd sem MFD_EXEC nem MFD_NOEXEC_SEAL, e buffer de
    // pixels nunca deve virar executavel. Kernel antigo recusa o flag (EINVAL): tenta de novo sem ele.
    long fd = syscall(__NR_memfd_create, "dds-buf", kMfdCloexec | kMfdAllowSealing | kMfdNoexecSeal);
    if (fd < 0 && errno == EINVAL) fd = syscall(__NR_memfd_create, "dds-buf", kMfdCloexec | kMfdAllowSealing);
    if (fd < 0) return 0;
    if (ftruncate(int(fd), off_t(bytes)) != 0 ||
        fcntl(int(fd), kFAddSeals, kSealSeal | kSealShrink | kSealGrow) != 0) {
        close(int(fd));
        return 0;
    }
    live_++;
    return uint64_t(fd) + 1;
}

void MemfdAllocator::release(uint64_t handle) {
    if (handle == 0) return;
    close(fd_of(handle));
    live_--;
}
