// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "appreg.h"

#include "../spawnd/lookup.h"

#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

bool registry_app_lookup(const char* root, uint32_t uid, AppMeta* out) {
    memset(out, 0, sizeof *out);
    AppInfo info;
    if (lookup_app(root, uid, &info) != LookupError::Ok) return false;
    out->bg_declared = bg_declared_from_permissions(info.permissions);
    return true;
}

namespace {
// "<uid>\n": cinco digitos (10000 a 19999) e a quebra de linha, nada mais.
bool read_home_at(const char* root, uint32_t* uid) {
    char path[512];
    const int w = snprintf(path, sizeof path, "%s/data/system/home", strcmp(root, "/") == 0 ? "" : root);
    if (w < 0 || size_t(w) >= sizeof path) return false;
    const int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) return false;
    struct stat st;
    char buf[16];
    ssize_t n = -1;
    if (fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 022) == 0 && st.st_size == 6) n = read(fd, buf, sizeof buf);
    close(fd);
    if (n != 6 || buf[5] != '\n' || buf[0] != '1') return false;
    uint32_t v = 0;
    for (int i = 0; i < 5; i++) {
        if (buf[i] < '0' || buf[i] > '9') return false;
        v = v * 10 + uint32_t(buf[i] - '0');
    }
    *uid = v;
    return true;
}

// O launcher e escolhido pelo OS (<root>/system); sem isso, pelo registro da pessoa.
bool read_home_file(const char* root, uint32_t* uid) {
    char sysroot[512];
    const int w = snprintf(sysroot, sizeof sysroot, "%s/system", strcmp(root, "/") == 0 ? "" : root);
    if (w > 0 && size_t(w) < sizeof sysroot && read_home_at(sysroot, uid)) return true;
    return read_home_at(root, uid);
}
}  // namespace

bool registry_is_home(const char* root, uint32_t uid) {
    if (!root || !launch_valid_base(root) || uid < 10000 || uid > 19999) return false;
    uint32_t chosen = 0;
    if (!read_home_file(root, &chosen) || chosen != uid) return false;
    AppInfo info;
    return lookup_app(root, uid, &info) == LookupError::Ok && info.home;
}

bool registry_next_app(const char* root, uint32_t after, uint32_t* uid, char* name, size_t cap) {
    return lookup_next_app(root, after, uid, name, cap);
}

bool registry_home_uid(const char* root, uint32_t* uid) {
    *uid = 0;
    uint32_t chosen = 0;
    if (!root || !launch_valid_base(root) || !read_home_file(root, &chosen)) return false;
    if (!registry_is_home(root, chosen)) return false;
    *uid = chosen;
    return true;
}
