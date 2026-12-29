// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "child_real.h"

#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/capability.h>
#include <linux/landlock.h>
#include <linux/seccomp.h>
#include "seccomp_filter.h"
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef PR_CAPBSET_READ
#define PR_CAPBSET_READ 23
#define PR_CAPBSET_DROP 24
#endif
#ifndef PR_CAP_AMBIENT
#define PR_CAP_AMBIENT 47
#define PR_CAP_AMBIENT_IS_SET 1
#define PR_CAP_AMBIENT_CLEAR_ALL 4
#endif
#ifndef PR_SET_NO_NEW_PRIVS
#define PR_SET_NO_NEW_PRIVS 38
#define PR_GET_NO_NEW_PRIVS 39
#endif

#ifndef __NR_landlock_create_ruleset
#define __NR_landlock_create_ruleset 444
#define __NR_landlock_add_rule 445
#define __NR_landlock_restrict_self 446
#endif
#ifndef LANDLOCK_ACCESS_FS_REFER
#define LANDLOCK_ACCESS_FS_REFER (1ULL << 13)
#endif
#ifndef LANDLOCK_ACCESS_FS_TRUNCATE
#define LANDLOCK_ACCESS_FS_TRUNCATE (1ULL << 14)
#endif
#ifndef LANDLOCK_ACCESS_FS_IOCTL_DEV
#define LANDLOCK_ACCESS_FS_IOCTL_DEV (1ULL << 15)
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

constexpr int kCapScan = 64;  // PR_CAPBSET_READ e AMBIENT_IS_SET dao EINVAL depois da ultima capability

int get_caps(struct __user_cap_data_struct d[2]) {
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
    return syscall(SYS_capget, &h, d) == 0 ? 0 : errno;
}

int set_caps(const struct __user_cap_data_struct d[2]) {
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
    return syscall(SYS_capset, &h, d) == 0 ? 0 : errno;
}

// Direitos de arquivo do Landlock que o kernel de versao `abi` conhece. A lista cresce com a
// versao (2: REFER, 3: TRUNCATE, 5: IOCTL_DEV); pedir um direito que o kernel nao conhece
// da EINVAL, entao o conjunto e cortado pela versao.
uint64_t ll_handled(int abi) {
    uint64_t r = LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_READ_FILE |
                 LANDLOCK_ACCESS_FS_READ_DIR | LANDLOCK_ACCESS_FS_REMOVE_DIR | LANDLOCK_ACCESS_FS_REMOVE_FILE |
                 LANDLOCK_ACCESS_FS_MAKE_CHAR | LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG |
                 LANDLOCK_ACCESS_FS_MAKE_SOCK | LANDLOCK_ACCESS_FS_MAKE_FIFO | LANDLOCK_ACCESS_FS_MAKE_BLOCK |
                 LANDLOCK_ACCESS_FS_MAKE_SYM;
    if (abi >= 2) r |= LANDLOCK_ACCESS_FS_REFER;
    if (abi >= 3) r |= LANDLOCK_ACCESS_FS_TRUNCATE;
    if (abi >= 5) r |= LANDLOCK_ACCESS_FS_IOCTL_DEV;
    return r;
}

// Os unicos direitos que valem para um caminho que nao e pasta.
constexpr uint64_t kLlFileRights = LANDLOCK_ACCESS_FS_EXECUTE | LANDLOCK_ACCESS_FS_WRITE_FILE |
                                   LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_TRUNCATE |
                                   LANDLOCK_ACCESS_FS_IOCTL_DEV;

// Libera `rights` (cortado pelo que o kernel trata) em `path`. Se o caminho nao existe, so
// e erro quando `required`.
int ll_allow(int ruleset, const char* path, uint64_t rights, uint64_t handled, bool required) {
    const int fd = open(path, O_PATH | O_CLOEXEC);
    if (fd < 0) return (errno == ENOENT && !required) ? 0 : errno;
    struct stat st;
    if (fstat(fd, &st) != 0) {
        const int e = errno;
        close(fd);
        return e;
    }
    rights &= handled;
    if (!S_ISDIR(st.st_mode)) rights &= kLlFileRights;
    struct landlock_path_beneath_attr pb;
    memset(&pb, 0, sizeof pb);
    pb.allowed_access = rights;
    pb.parent_fd = fd;
    const long r = syscall(__NR_landlock_add_rule, ruleset, LANDLOCK_RULE_PATH_BENEATH, &pb, 0u);
    const int e = r == 0 ? 0 : errno;
    close(fd);
    return e;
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

int RealChildOps::drop_caps() {
    struct __user_cap_data_struct d[2];
    int e = get_caps(d);
    if (e != 0) return e;
    const bool setpcap = (d[0].effective & (1u << CAP_SETPCAP)) != 0;
    if (setpcap) {
        for (int cap = 0; cap < kCapScan; cap++) {
            const int r = prctl(PR_CAPBSET_READ, cap, 0, 0, 0);
            if (r < 0) {
                if (errno == EINVAL) break;
                return errno;
            }
            if (r == 1 && prctl(PR_CAPBSET_DROP, cap, 0, 0, 0) != 0) return errno;
        }
    }
    if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0) != 0 && errno != EINVAL) return errno;
    memset(d, 0, sizeof d);
    if ((e = set_caps(d)) != 0) return e;

    // conferir lendo de volta, sem confiar no retorno do capset
    if ((e = get_caps(d)) != 0) return e;
    for (int i = 0; i < 2; i++)
        if (d[i].effective || d[i].permitted || d[i].inheritable) return EPERM;
    for (int cap = 0; cap < kCapScan; cap++) {
        const int r = prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_IS_SET, cap, 0, 0);
        if (r < 0) {
            if (errno == EINVAL) break;
            return errno;
        }
        if (r == 1) return EPERM;
        if (setpcap && prctl(PR_CAPBSET_READ, cap, 0, 0, 0) == 1) return EPERM;
    }
    return 0;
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

bool RealChildOps::add_read_dir(const char* dir) {
    if (!dir || extra_n_ >= int(sizeof extra_ / sizeof extra_[0])) return false;
    extra_[extra_n_++] = dir;
    return true;
}

int RealChildOps::landlock(const LaunchPlan& plan) {
    const long abi = syscall(__NR_landlock_create_ruleset, nullptr, size_t(0), LANDLOCK_CREATE_RULESET_VERSION);
    if (abi < 1) return errno ? errno : ENOSYS;  // sem Landlock: o app nao nasce sem a restricao
    const uint64_t handled = ll_handled(int(abi));
    struct landlock_ruleset_attr attr;
    memset(&attr, 0, sizeof attr);
    attr.handled_access_fs = handled;
    const int rs = int(syscall(__NR_landlock_create_ruleset, &attr, sizeof attr, 0u));
    if (rs < 0) return errno;

    constexpr uint64_t kRX = LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR | LANDLOCK_ACCESS_FS_EXECUTE;
    constexpr uint64_t kRW = LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_TRUNCATE;
    int e = ll_allow(rs, plan.app_dir, kRX, handled, true);
    if (e == 0) e = ll_allow(rs, plan.home, ~uint64_t(0), handled, true);  // tudo: e a pasta do proprio app
    if (e == 0) e = ll_allow(rs, "/lib", kRX, handled, false);
    if (e == 0) e = ll_allow(rs, "/lib64", kRX, handled, false);
    // bibliotecas do sistema para os apps (libcomponents, ADR-0006): so ler e executar
    if (e == 0) e = ll_allow(rs, "/system/framework", kRX, handled, false);
    if (e == 0) e = ll_allow(rs, "/dev/null", kRW, handled, false);
    for (int i = 0; e == 0 && i < extra_n_; i++) e = ll_allow(rs, extra_[i], kRX, handled, false);
    if (e == 0 && syscall(__NR_landlock_restrict_self, rs, 0u) != 0) e = errno;
    close(rs);
    return e;
}

int RealChildOps::seccomp() {
    struct sock_filter prog[kSeccompMaxInsns];
    const size_t n = seccomp_build(prog, kSeccompMaxInsns);
    if (n == 0) return ENOSYS;  // arquitetura sem filtro: o app nao nasce sem ele
    struct sock_fprog fp = {static_cast<unsigned short>(n), prog};
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &fp) != 0) return errno;
    return 0;
}
