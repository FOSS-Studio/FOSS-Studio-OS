// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "child_real.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef PR_SET_NO_NEW_PRIVS
#define PR_SET_NO_NEW_PRIVS 38
#define PR_GET_NO_NEW_PRIVS 39
#endif

namespace {

constexpr int kSlowCloseCap = 1 << 20;  // limite de fds do caminho lento

// close_range(first, last). ENOSYS se o kernel (ou o filtro de syscalls) nao tem.
int sys_close_range(unsigned first, unsigned last) {
#ifdef __NR_close_range
    if (syscall(__NR_close_range, first, last, 0u) == 0) return 0;
    return errno;
#else
    (void)first;
    (void)last;
    return ENOSYS;
#endif
}

// Fecha de first ate o limite de descritores, um a um. Se o limite passa do teto, recusa
// (sobraria descritor aberto).
int slow_close_range(int first, int keep) {
    struct rlimit rl;
    if (getrlimit(RLIMIT_NOFILE, &rl) != 0) return errno;
    if (rl.rlim_cur == RLIM_INFINITY || rl.rlim_cur > rlim_t(kSlowCloseCap)) return EOVERFLOW;
    for (int fd = first; fd < int(rl.rlim_cur); fd++)
        if (fd != keep) close(fd);  // EBADF e esperado
    return 0;
}

bool fallback_errno(int e) { return e == ENOSYS || e == EPERM; }

}  // namespace

bool child_ids_match(uint32_t real, uint32_t eff, uint32_t saved, uint32_t want) {
    return real == want && eff == want && saved == want;
}

int RealChildOps::join_cgroup(const char* cgroup_dir) {
    char path[kLaunchPathMax + 32];
    const int w = snprintf(path, sizeof path, "%s/cgroup.procs", cgroup_dir);
    if (w < 0 || size_t(w) >= sizeof path) return ENAMETOOLONG;
    const int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return errno;
    char buf[24];
    const int n = snprintf(buf, sizeof buf, "%d", int(getpid()));
    const ssize_t r = write(fd, buf, size_t(n));
    const int e = r < 0 ? errno : (r == n ? 0 : EIO);
    close(fd);
    return e;
}

int RealChildOps::drop_groups() {
    if (setgroups(0, nullptr) != 0) return errno;
    if (getgroups(0, nullptr) != 0) return EPERM;  // sobrou grupo
    return 0;
}

int RealChildOps::set_gid(uint32_t gid) {
    if (setresgid(gid, gid, gid) != 0) return errno;
    gid_t r, e, s;
    if (getresgid(&r, &e, &s) != 0) return errno;
    return child_ids_match(r, e, s, gid) ? 0 : EPERM;
}

int RealChildOps::set_uid(uint32_t uid) {
    if (setresuid(uid, uid, uid) != 0) return errno;
    uid_t r, e, s;
    if (getresuid(&r, &e, &s) != 0) return errno;
    return child_ids_match(r, e, s, uid) ? 0 : EPERM;
}

int RealChildOps::no_new_privs() {
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) return errno;
    if (prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) != 1) return EPERM;
    return 0;
}

int RealChildOps::close_fds(int keep_fd) {
    if (keep_fd < 3) return EINVAL;
    if (slow_close_) return slow_close_range(3, keep_fd);
    if (keep_fd > 3) {
        const int e = sys_close_range(3, unsigned(keep_fd) - 1);
        if (e != 0) return fallback_errno(e) ? slow_close_range(3, keep_fd) : e;
    }
    const int e = sys_close_range(unsigned(keep_fd) + 1, ~0u);
    if (e != 0) return fallback_errno(e) ? slow_close_range(3, keep_fd) : e;
    return 0;
}

int RealChildOps::stdio_null() {
    const int fd = open("/dev/null", O_RDWR);
    if (fd < 0) return errno;
    for (int i = 0; i < 3; i++)
        if (fd != i && dup2(fd, i) < 0) {
            const int e = errno;
            if (fd > 2) close(fd);
            return e;
        }
    if (fd > 2) close(fd);
    return 0;
}

int RealChildOps::change_dir(const char* dir) { return chdir(dir) == 0 ? 0 : errno; }

int RealChildOps::exec(const char* path, char* const argv[], char* const envp[]) {
    execve(path, argv, envp);
    return errno ? errno : EIO;
}
