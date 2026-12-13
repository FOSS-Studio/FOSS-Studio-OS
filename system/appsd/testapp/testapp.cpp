// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// App de TESTE (nao faz parte do sistema): escreve em $HOME/proof.txt o que o spawnd lhe deu
// (uid, gid, grupos, capabilities, no_new_privs, mascara de sinais, cgroup, pasta atual,
// descritores abertos) e fica dormindo. Tambem testa o que o Landlock deixa o app tocar
// (landlock-*; o /etc/services existe na imagem do QEMU) e repete uid, no_new_privs e capabilities pelas chamadas do sistema, porque o
// Landlock nega a leitura do /proc, de onde vem o resto. O seccomp-* mostra o filtro de chamadas. O stdio do app aponta para /dev/null, por isso o
// relatorio vai para arquivo.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/capability.h>
#include <sys/prctl.h>
#include <signal.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void copy_lines(FILE* out, const char* path, const char* const* keys, int nkeys, const char* label) {
    FILE* f = fopen(path, "r");
    if (!f) {
        fprintf(out, "%s: erro %s\n", label, strerror(errno));
        return;
    }
    char line[256];
    while (fgets(line, sizeof line, f)) {
        if (nkeys == 0) {
            fprintf(out, "%s: %s", label, line);
            continue;
        }
        for (int i = 0; i < nkeys; i++)
            if (strncmp(line, keys[i], strlen(keys[i])) == 0) fputs(line, out);
    }
    fclose(f);
}

// O que o app consegue fazer com um arquivo: "ok" ou o nome do erro. Com o Landlock do
// spawnd, so a propria pasta de dados e o codigo do app valem; o resto da "EACCES".
static const char* outcome(int fd) {
    if (fd >= 0) {
        close(fd);
        return "ok";
    }
    switch (errno) {
        case EACCES: return "EACCES";
        case ENOENT: return "ENOENT";
        case EPERM: return "EPERM";
        default: return "outro-erro";
    }
}

// Pelas chamadas do sistema, sem depender do /proc (que o Landlock nega ao app).
static void report_syscalls(FILE* f) {
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
    struct __user_cap_data_struct d[2] = {};
    if (syscall(SYS_capget, &h, d) == 0)
        fprintf(f, "caps-sys: eff=%08x%08x prm=%08x%08x\n", d[1].effective, d[0].effective, d[1].permitted, d[0].permitted);
    fprintf(f, "nnp-sys: %d\n", prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0));
    fprintf(f, "grupos-sys: %d\n", getgroups(0, nullptr));
    fprintf(f, "seccomp-sys: %d\n", prctl(PR_GET_SECCOMP, 0, 0, 0, 0));  // 2 = filtro ligado
}

// Uma chamada fora da lista do seccomp mata quem a faz: um filho de teste faz ptrace e o app
// conta como ele morreu (o app em si continua vivo).
static void report_seccomp(FILE* f) {
    fflush(f);
    const pid_t c = fork();
    if (c == 0) {
        syscall(SYS_ptrace, 0, 0, 0, 0);
        _exit(0);  // so chega aqui sem filtro
    }
    int st = 0;
    if (c > 0 && waitpid(c, &st, 0) == c)
        fprintf(f, "seccomp-ptrace: %s\n", WIFSIGNALED(st) && WTERMSIG(st) == SIGSYS ? "SIGSYS" : WIFEXITED(st) ? "passou" : "outro");
    else
        fprintf(f, "seccomp-ptrace: erro %s\n", strerror(errno));
}

static void report_landlock(FILE* f, const char* dir) {
    fprintf(f, "landlock-le-etc-services: %s\n", outcome(open("/etc/services", O_RDONLY)));
    fprintf(f, "landlock-le-proc: %s\n", outcome(open("/proc/self/status", O_RDONLY)));
    fprintf(f, "landlock-le-dev-null: %s\n", outcome(open("/dev/null", O_RDONLY)));
    char p[400];
    snprintf(p, sizeof p, "%s/escrita.tmp", dir);
    const char* mine = outcome(open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644));
    unlink(p);
    fprintf(f, "landlock-escreve-nos-proprios-dados: %s\n", mine);
    snprintf(p, sizeof p, "%s/../fora.tmp", dir);  // a pasta acima dos dados do app
    const char* out = outcome(open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644));
    unlink(p);
    fprintf(f, "landlock-escreve-fora: %s\n", out);
    snprintf(p, sizeof p, "%s/../system", dir);
    DIR* d = opendir(p);
    fprintf(f, "landlock-lista-dados-do-sistema: %s\n", d ? "ok" : (errno == EACCES ? "EACCES" : "outro-erro"));
    if (d) closedir(d);
}

int main() {
    const char* home = getenv("HOME");
    char dir[300];
    snprintf(dir, sizeof dir, "%s", home && *home ? home : "/");
    char tmp[340], dst[340];
    snprintf(tmp, sizeof tmp, "%s/proof.tmp", dir);
    snprintf(dst, sizeof dst, "%s/proof.txt", dir);
    FILE* f = fopen(tmp, "w");
    if (f) {
        fprintf(f, "pid: %ld\nuid: %ld\ngid: %ld\nHOME: %s\n", long(getpid()), long(getuid()), long(getgid()), home ? home : "(nenhum)");
        char cwd[300];
        fprintf(f, "cwd: %s\n", getcwd(cwd, sizeof cwd) ? cwd : "(erro)");
        const char* keys[] = {"Uid:", "Gid:", "Groups:", "NoNewPrivs:", "CapEff:", "CapPrm:", "CapBnd:", "Seccomp:", "SigBlk:", "SigIgn:"};
        copy_lines(f, "/proc/self/status", keys, 10, "status");
        copy_lines(f, "/proc/self/cgroup", nullptr, 0, "cgroup");
        if (DIR* d = opendir("/proc/self/fd")) {
            int fds = 0;
            while (readdir(d)) fds++;
            closedir(d);
            fprintf(f, "fds: %d\n", fds - 3);  // ".", ".." e o proprio descritor da pasta
        } else {
            fprintf(f, "fds: erro %s\n", strerror(errno));  // com o Landlock o /proc nao abre
        }
        report_syscalls(f);
        report_seccomp(f);
        report_landlock(f, dir);
        fclose(f);
        if (rename(tmp, dst) != 0) (void)unlink(tmp);
    }
    for (;;) sleep(3600);
}
