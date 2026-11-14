// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "output.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef RENAME_NOREPLACE
#define RENAME_NOREPLACE 1
#endif

bool next_free_name(const char* path, char* out, size_t cap) {
    const size_t len = strlen(path);
    const char* slash = strrchr(path, '/');
    const char* dot = strrchr(path, '.');
    size_t split = len;
    if (dot && (!slash || dot > slash + 1)) split = size_t(dot - path);
    for (int i = 2; i <= 99; i++) {
        const int w = snprintf(out, cap, "%.*s%d%s", int(split), path, i, path + split);
        if (w < 0 || size_t(w) >= cap) return false;
        struct stat st;
        if (lstat(out, &st) != 0 && errno == ENOENT) return true;
    }
    return false;
}

CommitResult commit_output(const char* tmp, const char* final_path) {
#ifdef __NR_renameat2
    const long r = syscall(__NR_renameat2, AT_FDCWD, tmp, AT_FDCWD, final_path, RENAME_NOREPLACE);
    if (r == 0) return CommitResult::Ok;
    if (errno == EEXIST) return CommitResult::Exists;
    if (errno != ENOSYS && errno != EINVAL && errno != EPERM && errno != EOPNOTSUPP)
        return CommitResult::Failed;
#endif
    // Reserva: janela minima de corrida (usuario unico).
    struct stat st;
    if (lstat(final_path, &st) == 0) return CommitResult::Exists;
    if (errno != ENOENT) return CommitResult::Failed;
    return rename(tmp, final_path) == 0 ? CommitResult::Ok : CommitResult::Failed;
}
