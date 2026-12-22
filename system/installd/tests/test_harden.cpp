// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Cada passo da prisao do decodificador, num processo filho de verdade. Trocar de uid exige root:
// sem root esse teste so confere que a troca falha limpa.
#include "harden.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

// Com AddressSanitizer o processo ja reserva centenas de GiB de enderecos e o runtime usa syscalls que o
// filtro mata (e o limite de memoria nao faz sentido): esses dois testes so valem sem sanitizer.
#if defined(__SANITIZE_ADDRESS__)
#define HARDEN_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define HARDEN_ASAN 1
#endif
#endif
#ifndef HARDEN_ASAN
#define HARDEN_ASAN 0
#endif

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

// Roda f num filho. Devolve o status do waitpid e o que o filho escreveu no pipe (ate 255 bytes).
template <class F> static int in_child(F f, char* out = nullptr, size_t cap = 0) {
    int pp[2];
    if (pipe(pp) != 0) return -1;
    const pid_t p = fork();
    if (p == 0) {
        close(pp[0]);
        f(pp[1]);
        _exit(0);
    }
    close(pp[1]);
    if (out) {
        size_t got = 0;
        ssize_t r;
        while (got + 1 < cap && (r = read(pp[0], out + got, cap - 1 - got)) > 0) got += size_t(r);
        out[got] = 0;
    }
    close(pp[0]);
    int st = 0;
    waitpid(p, &st, 0);
    return st;
}
// Tamanho atual do espaco de enderecos: o limite do teste e "isto + 64 MiB", porque em alguns sistemas
// (Android) o processo ja tem bem mais que 256 MiB mapeados.
static uint64_t vm_size() {
    FILE* f = fopen("/proc/self/statm", "r");
    unsigned long long pages = 0;
    if (f) {
        if (fscanf(f, "%llu", &pages) != 1) pages = 0;
        fclose(f);
    }
    return uint64_t(pages) * uint64_t(sysconf(_SC_PAGESIZE));
}
static bool killed_by_sys(int st) { return WIFSIGNALED(st) && WTERMSIG(st) == SIGSYS; }
static bool exited_ok(int st) { return WIFEXITED(st) && WEXITSTATUS(st) == 0; }

static void say(int fd, const char* s) {
    const ssize_t w = write(fd, s, strlen(s));
    (void)w;
}
static bool cap_eff_zero() {
    char b[2048];
    const int fd = open("/proc/self/status", O_RDONLY);
    const ssize_t n = fd >= 0 ? read(fd, b, sizeof b - 1) : -1;
    if (fd >= 0) close(fd);
    if (n <= 0) return false;
    b[n] = 0;
    const char* p = strstr(b, "CapEff:");
    return p && strstr(p, "0000000000000000") && strstr(p, "0000000000000000") < strchr(p, '\n');
}

int main() {
    char err[160];
    char out[256];

    {  // o programa BPF
        struct sock_filter f[64];
        const size_t n = harden_filter_build(f, 64);
        check("filtro-monta", n > 5 && n < 64);
        check("filtro-recusa-buffer-pequeno", harden_filter_build(f, 5) == 0);
    }

    {  // permissoes: zeradas (efetivo)
        int st = in_child([&](int w) {
            char e[160];
            if (!harden_clear_caps(e, sizeof e)) { say(w, "falhou"); return; }
            say(w, cap_eff_zero() ? "zero" : "nao-zero");
        }, out, sizeof out);
        check("caps-zeradas", exited_ok(st) && strcmp(out, "zero") == 0);
    }
    if (!HARDEN_ASAN) {  // limite de memoria
        int st = in_child([&](int w) {
            HardenOptions h;
            memset(&h, 0, sizeof h);
            h.as_limit = vm_size() + (64ull << 20);
            h.keep[0] = w;
            h.nkeep = 1;
            char e[160];
            if (!harden_process(h, e, sizeof e)) { say(w, "falhou"); return; }
            void* big = mmap(nullptr, 1ull << 30, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            void* ok = mmap(nullptr, 1 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            say(w, big == MAP_FAILED && ok != MAP_FAILED ? "limitado" : "livre");
        }, out, sizeof out);
        check("limite-de-memoria", exited_ok(st) && strcmp(out, "limitado") == 0);
    }
    {  // descritores herdados fecham, os de keep ficam; nao ganha privilegio; limites de arquivo e core
        int keep = open("/dev/null", O_RDONLY);
        int extra = open("/dev/null", O_RDONLY);
        int st = in_child([&](int w) {
            HardenOptions h;
            memset(&h, 0, sizeof h);
            h.keep[0] = keep;
            h.keep[1] = w;
            h.nkeep = 2;
            char e[160];
            if (!harden_process(h, e, sizeof e)) { say(w, "falhou"); return; }
            struct rlimit fs, core;
            getrlimit(RLIMIT_FSIZE, &fs);
            getrlimit(RLIMIT_CORE, &core);
            char r[96];
            snprintf(r, sizeof r, "%d%d%d%d", fcntl(keep, F_GETFD) >= 0, fcntl(extra, F_GETFD) < 0 && errno == EBADF,
                     prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 1, fs.rlim_cur == 0 && core.rlim_cur == 0);
            say(w, r);
        }, out, sizeof out);
        check("descritores-nnp-e-limites", exited_ok(st) && strcmp(out, "1111") == 0);
        close(keep);
        close(extra);
    }
    if (!HARDEN_ASAN) {  // seccomp: o laco do decodificador funciona; o resto mata com SIGSYS
        int st = in_child([&](int w) {
            char e[160];
            prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
            if (!harden_seccomp(e, sizeof e)) { say(w, "falhou"); return; }
            char buf[16];
            say(w, "ok-escrita");
            const ssize_t r = pread(0, buf, 1, 0);  // pread64 e permitido (pode falhar com ESPIPE, nao mata)
            (void)r;
            void* m = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (m != MAP_FAILED) munmap(m, 4096);
        }, out, sizeof out);
        check("seccomp-deixa-o-laco-passar", exited_ok(st) && strcmp(out, "ok-escrita") == 0);
    }
    struct Bad {
        const char* name;
        void (*run)();
    };
    const Bad bad[] = {
        {"open", [] { const int r = open("/etc/passwd", O_RDONLY); (void)r; }},
        {"openat", [] { const long r = syscall(SYS_openat, -100, "/etc/passwd", 0, 0); (void)r; }},
        {"socket", [] { const int r = socket(AF_UNIX, SOCK_STREAM, 0); (void)r; }},
        {"fork", [] { const long r = syscall(SYS_clone, 0, 0, 0, 0, 0); (void)r; }},
        {"execve", [] { const long r = syscall(SYS_execve, "/bin/true", nullptr, nullptr); (void)r; }},
        {"setuid", [] { const long r = syscall(SYS_setuid, 0); (void)r; }},
        {"unlink", [] { const long r = syscall(SYS_unlinkat, -100, "/tmp/x", 0); (void)r; }},
        {"ptrace", [] { const long r = syscall(SYS_ptrace, 0, 0, 0, 0); (void)r; }},
        {"kill", [] { const long r = syscall(SYS_kill, getpid(), 0); (void)r; }},
        {"prctl", [] { const long r = syscall(SYS_prctl, PR_GET_DUMPABLE, 0, 0, 0, 0); (void)r; }},
        {"getpid", [] { const long r = syscall(SYS_getpid); (void)r; }},
    };
    for (const Bad& b : bad) {
        char name[64];
        snprintf(name, sizeof name, "seccomp-mata-%s", b.name);
        const int st = in_child([&](int) {
            char e[160];
            prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);
            if (!harden_seccomp(e, sizeof e)) _exit(77);
            b.run();
        });
        check(name, killed_by_sys(st));
    }
    if (getuid() == 0) {
        int st = in_child([&](int w) {
            char e[160];
            if (!harden_drop_ids(1004, 1004, e, sizeof e)) { say(w, e); return; }
            gid_t g[4];
            char r[64];
            snprintf(r, sizeof r, "%u %u %u %u %d", getuid(), geteuid(), getgid(), getegid(), getgroups(4, g));
            say(w, r);
        }, out, sizeof out);
        check("troca-de-uid-e-gid-sem-grupos", exited_ok(st) && strcmp(out, "1004 1004 1004 1004 0") == 0);
        st = in_child([&](int w) {
            HardenOptions h;
            memset(&h, 0, sizeof h);
            h.uid = h.gid = 1004;
            h.seccomp = true;
            h.as_limit = 64ull << 20;
            h.keep[0] = w;
            h.nkeep = 1;
            char e[160];
            if (!harden_process(h, e, sizeof e)) { say(w, e); return; }
            say(w, "preso");
            const long r = syscall(SYS_setuid, 0);  // seccomp mata antes de o kernel responder
            (void)r;
        }, out, sizeof out);
        check("harden-completo-escreve-e-morre-ao-tentar-setuid", killed_by_sys(st) && strcmp(out, "preso") == 0);
        st = in_child([&](int w) {
            char e[160];
            if (!harden_drop_ids(1004, 1004, e, sizeof e) || !harden_clear_caps(e, sizeof e)) { say(w, "falhou"); return; }
            // depois de largar: voltar a root nao funciona
            say(w, setuid(0) != 0 && getuid() == 1004 ? "preso" : "solto");
        }, out, sizeof out);
        check("nao-volta-a-root", exited_ok(st) && strcmp(out, "preso") == 0);
    } else {
        int st = in_child([&](int w) {
            char e[160];
            say(w, harden_drop_ids(1004, 1004, e, sizeof e) ? "trocou" : "recusou");
        }, out, sizeof out);
        // no Android o filtro do proprio sistema mata app que tenta trocar de uid: tambem vale como recusa
        check("sem-root-a-troca-de-uid-recusa", (exited_ok(st) && strcmp(out, "recusou") == 0) || killed_by_sys(st));
    }
    (void)err;

    if (failures) printf("%d teste(s) falharam\n", failures);
    else printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
