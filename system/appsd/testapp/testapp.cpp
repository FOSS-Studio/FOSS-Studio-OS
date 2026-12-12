// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// App de TESTE (nao faz parte do sistema): escreve em $HOME/proof.txt o que o spawnd lhe deu
// (uid, gid, grupos, capabilities, no_new_privs, mascara de sinais, cgroup, pasta atual,
// descritores abertos) e fica dormindo. O stdio do app aponta para /dev/null, por isso o
// relatorio vai para arquivo.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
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
        copy_lines(f, "/proc/self/status", keys, 10, "");
        copy_lines(f, "/proc/self/cgroup", nullptr, 0, "cgroup");
        int fds = 0;
        if (DIR* d = opendir("/proc/self/fd")) {
            while (readdir(d)) fds++;
            closedir(d);
            fds -= 3;  // ".", ".." e o proprio descritor da pasta
        }
        fprintf(f, "fds: %d\n", fds);
        fclose(f);
        if (rename(tmp, dst) != 0) (void)unlink(tmp);
    }
    for (;;) sleep(3600);
}
