// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "initfs.h"

#include <ftw.h>

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int RealInitFs::read_file(const char* path, char* buf, size_t cap, size_t* n) {
    *n = 0;
    if (cap == 0) return EINVAL;
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return errno;
    size_t got = 0;
    int err = 0;
    while (got + 1 < cap) {
        const ssize_t r = read(fd, buf + got, cap - 1 - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            err = errno;
            break;
        }
        if (r == 0) break;
        got += size_t(r);
    }
    close(fd);
    buf[got] = 0;
    *n = got;
    return err;
}

int RealInitFs::write_file(const char* path, const char* text) {
    const int fd = open(path, O_WRONLY | O_TRUNC | O_CLOEXEC);
    if (fd < 0) return errno;
    const size_t len = strlen(text);
    ssize_t w;
    do w = write(fd, text, len);
    while (w < 0 && errno == EINTR);
    const int err = w < 0 ? errno : (size_t(w) == len ? 0 : EIO);
    close(fd);
    return err;
}

int RealInitFs::make_dir(const char* path, mode_t mode) { return mkdir(path, mode) == 0 ? 0 : errno; }

int RealInitFs::change_owner(const char* path, uid_t uid, gid_t gid) {
    return fchownat(AT_FDCWD, path, uid, gid, AT_SYMLINK_NOFOLLOW) == 0 ? 0 : errno;
}

namespace {
uid_t g_tree_uid;
gid_t g_tree_gid;
int g_tree_err;
int tree_cb(const char* p, const struct stat*, int, struct FTW*) {
    if (fchownat(AT_FDCWD, p, g_tree_uid, g_tree_gid, AT_SYMLINK_NOFOLLOW) != 0 && g_tree_err == 0) g_tree_err = errno;
    return 0;  // segue mesmo com erro: melhor deixar o resto certo
}
}  // namespace

int RealInitFs::change_owner_tree(const char* path, uid_t uid, gid_t gid) {
    struct stat st;
    if (lstat(path, &st) != 0) return errno;
    if (st.st_uid == uid) return 0;  // ja e do servico: nao refaz a arvore a cada boot
    g_tree_uid = uid;
    g_tree_gid = gid;
    g_tree_err = 0;
    if (nftw(path, tree_cb, 16, FTW_PHYS | FTW_MOUNT) != 0 && g_tree_err == 0) g_tree_err = errno ? errno : EIO;
    return g_tree_err;
}
