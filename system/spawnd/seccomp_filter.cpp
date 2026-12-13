// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "seccomp_filter.h"

#include <linux/audit.h>
#include <linux/seccomp.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <termios.h>

#include <vector>

// Numeros da tabela generica (iguais em x86_64 e aarch64) que cabecalhos antigos nao trazem.
#ifndef __NR_pidfd_send_signal
#define __NR_pidfd_send_signal 424
#endif
#ifndef __NR_pidfd_open
#define __NR_pidfd_open 434
#endif
#ifndef __NR_clone3
#define __NR_clone3 435
#endif
#ifndef __NR_close_range
#define __NR_close_range 436
#endif
#ifndef __NR_faccessat2
#define __NR_faccessat2 439
#endif
#ifndef __NR_epoll_pwait2
#define __NR_epoll_pwait2 441
#endif
#ifndef __NR_landlock_create_ruleset
#define __NR_landlock_create_ruleset 444
#define __NR_landlock_add_rule 445
#define __NR_landlock_restrict_self 446
#endif
#ifndef __NR_futex_waitv
#define __NR_futex_waitv 449
#endif
#ifndef __NR_fchmodat2
#define __NR_fchmodat2 452
#endif
#ifndef SECCOMP_RET_KILL_PROCESS
#define SECCOMP_RET_KILL_PROCESS 0x80000000U
#endif

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "os argumentos sao lidos pela palavra baixa, em little-endian");

namespace {

constexpr uint32_t kArgOff = 16;  // offsetof(struct seccomp_data, args)
constexpr int kAfUnix = 1, kAfInet = 2, kAfInet6 = 10;
// clone: flags que criam espacos de nomes novos (mount, cgroup, uts, ipc, user, pid, net).
constexpr uint32_t kCloneNewMask = 0x00020000u | 0x02000000u | 0x04000000u | 0x08000000u | 0x10000000u | 0x20000000u | 0x40000000u;

const long kAllowed[] = {
#include "seccomp_allow.inc"
};

struct Prog {
    std::vector<sock_filter> v;
    void add(uint16_t code, uint32_t k, uint8_t jt = 0, uint8_t jf = 0) { v.push_back(sock_filter{code, jt, jf, k}); }
    void load_nr() { add(BPF_LD | BPF_W | BPF_ABS, 0); }
    void load_arg(int i) { add(BPF_LD | BPF_W | BPF_ABS, kArgOff + 8u * i); }
    void ret(uint32_t a) { add(BPF_RET | BPF_K, a); }
    void jeq(uint32_t k, uint8_t jt, uint8_t jf) { add(BPF_JMP | BPF_JEQ | BPF_K, k, jt, jf); }
};

// Se a chamada e `nr`: mata quando o argumento `arg` e igual a algum de `vals`; senao libera.
void kill_if_arg_in(Prog& p, long nr, int arg, std::initializer_list<uint32_t> vals) {
    const uint8_t n = uint8_t(vals.size());
    p.jeq(uint32_t(nr), 0, uint8_t(n + 3));
    p.load_arg(arg);
    uint8_t k = 0;
    for (uint32_t v : vals) p.jeq(v, uint8_t(n - k), 0), k++;
    p.ret(SECCOMP_RET_ALLOW);  // nenhum valor bateu
    p.ret(SECCOMP_RET_KILL_PROCESS);
}

// Se a chamada e `nr`: libera so quando o argumento `arg` e igual a algum de `vals`.
void allow_if_arg_in(Prog& p, long nr, int arg, std::initializer_list<uint32_t> vals) {
    const uint8_t n = uint8_t(vals.size());
    p.jeq(uint32_t(nr), 0, uint8_t(n + 3));
    p.load_arg(arg);
    uint8_t k = 0;
    for (uint32_t v : vals) p.jeq(v, uint8_t(n - k), 0), k++;
    p.ret(SECCOMP_RET_KILL_PROCESS);
    p.ret(SECCOMP_RET_ALLOW);
}

// Se a chamada e `nr`: mata quando algum bit de `mask` esta ligado em `arg`.
void kill_if_bits(Prog& p, long nr, int arg, uint32_t mask) {
    p.jeq(uint32_t(nr), 0, 4);
    p.load_arg(arg);
    p.add(BPF_JMP | BPF_JSET | BPF_K, mask, 0, 1);
    p.ret(SECCOMP_RET_KILL_PROCESS);
    p.ret(SECCOMP_RET_ALLOW);
}

}  // namespace

uint32_t seccomp_native_arch() {
#if defined(__x86_64__)
    return AUDIT_ARCH_X86_64;
#elif defined(__aarch64__)
    return AUDIT_ARCH_AARCH64;
#else
    return 0;
#endif
}

size_t seccomp_build(struct sock_filter* out, size_t cap) {
    const uint32_t arch = seccomp_native_arch();
    if (arch == 0) return 0;
    Prog p;
    // arquitetura errada (ABI de 32 bits, por exemplo): numeros de outra tabela, mata
    p.add(BPF_LD | BPF_W | BPF_ABS, 4);
    p.jeq(arch, 1, 0);
    p.ret(SECCOMP_RET_KILL_PROCESS);
    p.load_nr();
#if defined(__x86_64__)
    // ABI x32: o bit 30 do numero marca outra tabela; nenhum numero dela e permitido
    p.add(BPF_JMP | BPF_JSET | BPF_K, 0x40000000u, 0, 1);
    p.ret(SECCOMP_RET_KILL_PROCESS);
#endif
    // clone3 recebe os argumentos por ponteiro (o filtro nao os ve): responde ENOSYS e a libc
    // cai para clone, que o filtro confere
    p.jeq(uint32_t(__NR_clone3), 0, 1);
    p.ret(SECCOMP_RET_ERRNO | 38 /* ENOSYS */);
    kill_if_bits(p, __NR_clone, 0, kCloneNewMask);
    allow_if_arg_in(p, __NR_socket, 0, {kAfUnix, kAfInet, kAfInet6});
    allow_if_arg_in(p, __NR_socketpair, 0, {kAfUnix, kAfInet, kAfInet6});
    kill_if_arg_in(p, __NR_ioctl, 1, {uint32_t(TIOCSTI), 0x541Cu /* TIOCLINUX */});
    for (long nr : kAllowed) {
        p.jeq(uint32_t(nr), 0, 1);
        p.ret(SECCOMP_RET_ALLOW);
    }
    p.ret(SECCOMP_RET_KILL_PROCESS);
    if (p.v.size() > cap || p.v.size() > kSeccompMaxInsns) return 0;
    for (size_t i = 0; i < p.v.size(); i++) out[i] = p.v[i];
    return p.v.size();
}
