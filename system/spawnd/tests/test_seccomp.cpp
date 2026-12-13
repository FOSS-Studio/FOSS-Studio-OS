// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Filtro seccomp do app, conferido sem instalar nada: um interpretador de BPF classico roda o
// programa contra uma struct seccomp_data montada aqui e devolve a decisao.
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/ioctl.h>
#include <termios.h>

#include "seccomp_filter.h"

static int failures = 0;
static void check(const char* n, bool ok) {
    if (!ok) failures++;
    printf("%s %s\n", ok ? "ok" : "FALHOU", n);
}

struct SysName {
    const char* name;
    long nr;
};
#include "seccomp_names.inc"

// Roda o programa; devolve a acao (SECCOMP_RET_*), ou 0xFFFFFFFE se o programa esta quebrado.
static uint32_t run(const sock_filter* p, size_t n, const seccomp_data& d) {
    uint32_t a = 0;
    size_t pc = 0;
    for (size_t steps = 0; pc < n && steps < 100000; steps++) {
        const sock_filter& i = p[pc];
        switch (i.code) {
            case BPF_LD | BPF_W | BPF_ABS: {
                if (i.k + 4 > sizeof d || (i.k & 3)) return 0xFFFFFFFE;
                memcpy(&a, reinterpret_cast<const uint8_t*>(&d) + i.k, 4);
                pc++;
                break;
            }
            case BPF_JMP | BPF_JEQ | BPF_K: pc += 1 + (a == i.k ? i.jt : i.jf); break;
            case BPF_JMP | BPF_JSET | BPF_K: pc += 1 + ((a & i.k) ? i.jt : i.jf); break;
            case BPF_RET | BPF_K: return i.k;
            default: return 0xFFFFFFFE;
        }
    }
    return 0xFFFFFFFE;  // caiu para fora do programa
}

static uint32_t decide(const sock_filter* p, size_t n, long nr, uint64_t a0 = 0, uint64_t a1 = 0, uint32_t arch = 0) {
    seccomp_data d;
    memset(&d, 0, sizeof d);
    d.nr = int(nr);
    d.arch = arch ? arch : seccomp_native_arch();
    d.args[0] = a0;
    d.args[1] = a1;
    return run(p, n, d);
}

int main() {
    static sock_filter f[kSeccompMaxInsns];
    const size_t n = seccomp_build(f, kSeccompMaxInsns);
    const uint32_t ARCH = seccomp_native_arch();
    check("arquitetura-suportada", ARCH != 0);
    check("filtro-montado", n > 0 && n <= kSeccompMaxInsns);
    check("sem-espaco-nao-monta", seccomp_build(f, 10) == 0 && seccomp_build(f, 0) == 0);
    check("filtro-bem-formado-de-novo", seccomp_build(f, kSeccompMaxInsns) == n);

    // todo salto cai dentro do programa e todo caminho termina em RET
    {
        bool ok = true;
        for (size_t i = 0; i < n; i++) {
            const sock_filter& x = f[i];
            if (BPF_CLASS(x.code) == BPF_JMP && (i + 1 + x.jt >= n || i + 1 + x.jf >= n)) ok = false;
        }
        check("saltos-ficam-dentro-do-programa", ok && BPF_CLASS(f[n - 1].code) == BPF_RET);
    }

    const uint32_t ALLOW = SECCOMP_RET_ALLOW, KILL = SECCOMP_RET_KILL_PROCESS;
    check("arquitetura-errada-mata", decide(f, n, __NR_read, 0, 0, ARCH == AUDIT_ARCH_X86_64 ? AUDIT_ARCH_AARCH64 : AUDIT_ARCH_X86_64) == KILL);
    check("arquitetura-de-32-bits-mata", decide(f, n, __NR_read, 0, 0, AUDIT_ARCH_ARM) == KILL);
    check("arquitetura-zero-mata", [&] {
        seccomp_data d;
        memset(&d, 0, sizeof d);
        d.nr = __NR_read;
        return run(f, n, d) == KILL;
    }());
#if defined(__x86_64__)
    check("x32-mata", decide(f, n, 0x40000000L | __NR_read) == KILL);
    check("x32-write-mata", decide(f, n, 0x40000000L | __NR_write) == KILL);
#endif

    for (const SysName& s : kMustAllow) check((std::string("permite-") + s.name).c_str(), decide(f, n, s.nr) == ALLOW);
    for (const SysName& s : kDenied) check((std::string("nega-") + s.name).c_str(), decide(f, n, s.nr) == KILL);
    {
        bool all = true;
        for (const SysName& s : kAllowed)
            if (s.nr != __NR_clone && decide(f, n, s.nr) != ALLOW) all = false;
        check("tudo-da-lista-de-permitidas-passa", all);
    }
    {  // numero que nao existe, grande, negativo
        bool all = true;
        for (long nr : {9999L, 100000L, 0x7fffffffL, 600L, 5000L})
            if (decide(f, n, nr) != KILL) all = false;
        check("numero-desconhecido-mata", all);
        check("numero-negativo-mata", decide(f, n, -1) == KILL);
    }
    {  // nada fora da lista passa: varre a faixa inteira
        bool ok = true;
        int allowed = 0;
        for (long nr = 0; nr < 1200; nr++) {
            const uint32_t r = decide(f, n, nr);
            const bool listed = [&] {
                for (const SysName& s : kAllowed)
                    if (s.nr == nr) return true;
                return nr == __NR_clone || nr == __NR_socket || nr == __NR_socketpair || nr == __NR_ioctl;
            }();
            if (nr == __NR_clone3) {
                if (r != (SECCOMP_RET_ERRNO | ENOSYS)) ok = false;
            } else if (r == ALLOW) {
                allowed++;
                if (!listed) ok = false;
            } else if (r != KILL && !(nr == __NR_clone || nr == __NR_socket || nr == __NR_socketpair || nr == __NR_ioctl)) {
                ok = false;
            }
        }
        check("so-passa-o-que-esta-na-lista", ok && allowed > 100);
    }

    check("clone3-responde-ENOSYS", decide(f, n, __NR_clone3) == (SECCOMP_RET_ERRNO | ENOSYS));
    // clone: criar thread passa; espaco de nomes novo mata
    {
        const uint64_t thread = 0x00000100 | 0x00000200 | 0x00000400 | 0x00000800 | 0x00010000 | 0x00040000 | 0x00200000 | 0x00400000;
        check("clone-de-thread-passa", decide(f, n, __NR_clone, thread) == ALLOW);
        check("clone-de-fork-passa", decide(f, n, __NR_clone, 17 /* SIGCHLD */) == ALLOW);
        check("clone-newuser-mata", decide(f, n, __NR_clone, thread | 0x10000000) == KILL);
        check("clone-newns-mata", decide(f, n, __NR_clone, 0x00020000) == KILL);
        check("clone-newpid-mata", decide(f, n, __NR_clone, 0x20000000) == KILL);
        check("clone-newnet-mata", decide(f, n, __NR_clone, 0x40000000) == KILL);
        check("clone-newipc-mata", decide(f, n, __NR_clone, 0x08000000) == KILL);
        check("clone-newuts-mata", decide(f, n, __NR_clone, 0x04000000) == KILL);
        check("clone-newcgroup-mata", decide(f, n, __NR_clone, 0x02000000) == KILL);
        check("clone-newuser-com-bits-altos-mata", decide(f, n, __NR_clone, 0xABCD000000000000ULL | 0x10000000) == KILL);
    }
    // socket: so unix, inet e inet6
    for (int dom : {AF_UNIX, AF_INET, AF_INET6}) {
        check((std::string("socket-familia-") + std::to_string(dom) + "-passa").c_str(), decide(f, n, __NR_socket, dom) == ALLOW);
        check((std::string("socketpair-familia-") + std::to_string(dom) + "-passa").c_str(), decide(f, n, __NR_socketpair, dom) == ALLOW);
    }
    for (int dom : {AF_NETLINK, AF_PACKET, AF_VSOCK, AF_BLUETOOTH, AF_ALG, AF_KEY, AF_UNSPEC, 0, 45, 255}) {
        check((std::string("socket-familia-") + std::to_string(dom) + "-mata").c_str(), decide(f, n, __NR_socket, dom) == KILL);
        check((std::string("socketpair-familia-") + std::to_string(dom) + "-mata").c_str(), decide(f, n, __NR_socketpair, dom) == KILL);
    }
    check("socket-tipo-no-argumento-1-nao-engana", decide(f, n, __NR_socket, AF_NETLINK, AF_UNIX) == KILL);
    // ioctl: TIOCSTI e TIOCLINUX matam, o resto passa
    check("ioctl-tiocsti-mata", decide(f, n, __NR_ioctl, 0, TIOCSTI) == KILL);
    check("ioctl-tioclinux-mata", decide(f, n, __NR_ioctl, 0, 0x541C) == KILL);
    check("ioctl-tcgets-passa", decide(f, n, __NR_ioctl, 0, TCGETS) == ALLOW);
    check("ioctl-fionread-passa", decide(f, n, __NR_ioctl, 0, FIONREAD) == ALLOW);
    check("ioctl-argumento-0-nao-engana", decide(f, n, __NR_ioctl, TIOCSTI, TCGETS) == ALLOW);

    // o filtro nunca devolve outra acao
    {
        bool ok = true;
        for (long nr = -3; nr < 1500; nr++) {
            const uint32_t r = decide(f, n, nr, nr, nr);
            if (r != ALLOW && r != KILL && r != (SECCOMP_RET_ERRNO | ENOSYS)) ok = false;
        }
        check("so-tres-respostas-possiveis", ok);
    }

    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
