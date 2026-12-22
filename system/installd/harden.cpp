// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "harden.h"

#include <errno.h>
#include <grp.h>
#include <linux/capability.h>
#include <linux/audit.h>
#include <linux/seccomp.h>
#include <stdio.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#ifndef SECCOMP_RET_KILL_PROCESS
#define SECCOMP_RET_KILL_PROCESS 0x80000000U
#endif
#ifndef PR_CAP_AMBIENT
#define PR_CAP_AMBIENT 47
#define PR_CAP_AMBIENT_CLEAR_ALL 4
#endif

namespace {

bool fail(char* err, size_t cap, const char* what) {
    snprintf(err, cap, "%s: %s", what, strerror(errno));
    return false;
}

#if defined(__x86_64__)
constexpr uint32_t kArch = AUDIT_ARCH_X86_64;
#elif defined(__aarch64__)
constexpr uint32_t kArch = AUDIT_ARCH_AARCH64;
#else
constexpr uint32_t kArch = 0;
#endif

// O laco do decodificador usa so isto: ler o pedido, ler o pacote, escrever a resposta, e a memoria
// do zstd (brk/mmap). Nao abre arquivo, nao cria processo, nao abre socket.
const int kAllowed[] = {
    SYS_read, SYS_write, SYS_pread64, SYS_close,
    SYS_exit, SYS_exit_group, SYS_rt_sigreturn,
    SYS_brk, SYS_mmap, SYS_munmap, SYS_mremap, SYS_mprotect, SYS_madvise,
};

}  // namespace

size_t harden_filter_build(struct sock_filter* out, size_t cap) {
    if (kArch == 0) return 0;
    const size_t n = sizeof kAllowed / sizeof kAllowed[0];
    const size_t total = 4 + 2 * n + 1;  // arquitetura (3) + carrega nr (1) + (comparacao, permite)*n + mata
    if (cap < total + 1) return 0;
    size_t k = 0;
    out[k++] = BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, arch));
    out[k++] = BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, kArch, 1, 0);
    out[k++] = BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);
    out[k++] = BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr));
    for (size_t i = 0; i < n; i++) {
        out[k++] = BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, uint32_t(kAllowed[i]), 0, 1);
        out[k++] = BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);
    }
    out[k++] = BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_KILL_PROCESS);
    return k;
}

bool harden_seccomp(char* err, size_t errcap) {
    struct sock_filter f[64];
    const size_t n = harden_filter_build(f, 64);
    if (n == 0) {
        snprintf(err, errcap, "seccomp: arquitetura nao suportada");
        return false;
    }
    struct sock_fprog prog = {static_cast<unsigned short>(n), f};
    if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &prog, 0, 0) != 0) return fail(err, errcap, "seccomp");
    return true;
}

bool harden_drop_ids(uint32_t uid, uint32_t gid, char* err, size_t errcap) {
    if (setgroups(0, nullptr) != 0) return fail(err, errcap, "setgroups");
    if (setresgid(gid, gid, gid) != 0) return fail(err, errcap, "setresgid");
    if (setresuid(uid, uid, uid) != 0) return fail(err, errcap, "setresuid");
    if (getuid() != uid || geteuid() != uid || getgid() != gid || getegid() != gid) {
        snprintf(err, errcap, "uid/gid nao ficaram como pedido");
        return false;
    }
    return true;
}

bool harden_clear_caps(char* err, size_t errcap) {
    // Tira do limite maximo o que der (precisa de CAP_SETPCAP; sem ela o limite ja nao importa
    // depois do capset abaixo, que zera permitido e efetivo).
    (void)prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_CLEAR_ALL, 0, 0, 0);
    for (int c = 0; c <= 63; c++)
        if (prctl(PR_CAPBSET_READ, c) == 1) (void)prctl(PR_CAPBSET_DROP, c);
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
    struct __user_cap_data_struct d[2];
    memset(d, 0, sizeof d);
    if (syscall(SYS_capset, &h, d) != 0) return fail(err, errcap, "capset");
    return true;
}

bool harden_process(const HardenOptions& o, char* err, size_t errcap) {
    // 1. descritores: so os de `keep`
    long maxfd = sysconf(_SC_OPEN_MAX);
    if (maxfd < 0 || maxfd > 4096) maxfd = 4096;
    for (int fd = 3; fd < maxfd; fd++) {
        bool keep = false;
        for (size_t i = 0; i < o.nkeep; i++)
            if (o.keep[i] == fd) keep = true;
        if (!keep) (void)close(fd);
    }
    // 2. nunca ganha privilegio de novo (exec de setuid, etc.)
    if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) != 0) return fail(err, errcap, "no_new_privs");
    // 3. limites
    struct rlimit zero = {0, 0};
    if (setrlimit(RLIMIT_CORE, &zero) != 0) return fail(err, errcap, "RLIMIT_CORE");
    if (setrlimit(RLIMIT_FSIZE, &zero) != 0) return fail(err, errcap, "RLIMIT_FSIZE");
    if (o.as_limit) {
        struct rlimit as = {o.as_limit, o.as_limit};
        if (setrlimit(RLIMIT_AS, &as) != 0) return fail(err, errcap, "RLIMIT_AS");
    }
    // 4. uid e permissoes
    if (o.uid != 0 && !harden_drop_ids(o.uid, o.gid, err, errcap)) return false;
    if (!harden_clear_caps(err, errcap)) return false;
    // 5. seccomp por ultimo: os passos acima usam chamadas que o filtro proibe
    if (o.seccomp && !harden_seccomp(err, errcap)) return false;
    return true;
}
