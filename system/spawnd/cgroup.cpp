// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "cgroup.h"

#include "launch.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

bool dir_ok(const char* dir) {
    return dir && strcmp(dir, "/") != 0 && launch_valid_base(dir);
}

// Escreve text em <dir>/<file>, sem criar o arquivo.
int write_file(const char* dir, const char* file, const char* text) {
    char path[kLaunchPathMax + 32];
    const int w = snprintf(path, sizeof path, "%s/%s", dir, file);
    if (w < 0 || size_t(w) >= sizeof path) return ENAMETOOLONG;
    const int fd = open(path, O_WRONLY | O_TRUNC | O_CLOEXEC);
    if (fd < 0) return errno;
    const size_t n = strlen(text);
    const ssize_t r = write(fd, text, n);
    const int e = r < 0 ? errno : (size_t(r) == n ? 0 : EIO);
    close(fd);
    return e;
}

int write_num(const char* dir, const char* file, uint64_t v) {
    char b[24];
    snprintf(b, sizeof b, "%llu", static_cast<unsigned long long>(v));
    return write_file(dir, file, b);
}

}  // namespace

int cg_mkdir(const char* dir) {
    if (!dir_ok(dir)) return EINVAL;
    return mkdir(dir, 0755) == 0 ? 0 : errno;
}

int cg_write_limits(const char* dir, const AppLimits& l) {
    if (!dir_ok(dir)) return EINVAL;
    int e;
    if ((e = write_num(dir, "memory.max", l.mem_max)) != 0) return e;
    if ((e = write_num(dir, "memory.high", l.mem_high)) != 0) return e;
    if ((e = write_num(dir, "cpu.weight", l.cpu_weight)) != 0) return e;
    return write_num(dir, "pids.max", l.pids_max);
}

int cg_create(const char* dir, const AppLimits& l) {
    int e = cg_mkdir(dir);
    if (e != 0) return e;  // inclusive EEXIST: a pasta de antes nao e nossa para apagar
    e = cg_write_limits(dir, l);
    if (e != 0) {
        rmdir(dir);
        return e;
    }
    return 0;
}

int cg_set_state(const char* dir, uint64_t mem_total, uint32_t state) {
    if (!dir_ok(dir)) return EINVAL;
    AppLimits l;
    if (!app_limits(mem_total, state, &l)) return EINVAL;
    int e;
    if ((e = write_num(dir, "memory.high", l.mem_high)) != 0) return e;
    return write_num(dir, "cpu.weight", l.cpu_weight);
}

int cg_kill(const char* dir) {
    if (!dir_ok(dir)) return EINVAL;
    return write_file(dir, "cgroup.kill", "1");
}

int cg_remove(const char* dir) {
    if (!dir_ok(dir)) return EINVAL;
    return rmdir(dir) == 0 ? 0 : errno;
}
