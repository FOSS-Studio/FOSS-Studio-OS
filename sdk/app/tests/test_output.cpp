// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "output.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tmpdir.h"

static int failures = 0;
static char dir[64];

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static void P(const char* rel, char* out, size_t cap) { snprintf(out, cap, "%s/%s", dir, rel); }

static void touch(const char* rel, const char* content) {
    char p[256];
    P(rel, p, sizeof p);
    const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        const ssize_t w = write(fd, content, strlen(content));
        (void)w;
        close(fd);
    }
}

static bool content_is(const char* rel, const char* want) {
    char p[256], buf[64] = {0};
    P(rel, p, sizeof p);
    const int fd = open(p, O_RDONLY);
    if (fd < 0) return false;
    const ssize_t r = read(fd, buf, sizeof buf - 1);
    close(fd);
    return r >= 0 && strcmp(buf, want) == 0;
}

static bool exists(const char* rel) {
    char p[256];
    struct stat st;
    P(rel, p, sizeof p);
    return lstat(p, &st) == 0;
}

int main() {
    tmp_template(dir, sizeof dir, "outXXXXXX");
    if (!mkdtemp(dir)) { printf("mkdtemp falhou\n"); return 1; }
    char in[256], out[256], want[256];

    P("saida.app", in, sizeof in);
    P("saida2.app", want, sizeof want);
    check("livre-2", next_free_name(in, out, sizeof out) && strcmp(out, want) == 0);

    touch("saida2.app", "x");
    P("saida3.app", want, sizeof want);
    check("pula-ocupado", next_free_name(in, out, sizeof out) && strcmp(out, want) == 0);

    {
        char p[256];
        P("saida3.app", p, sizeof p);
        const int sl = symlink("/nao/existe", p);  // symlink quebrado conta como ocupado
        (void)sl;
        P("saida4.app", want, sizeof want);
        check("symlink-quebrado-ocupa", next_free_name(in, out, sizeof out) && strcmp(out, want) == 0);
    }

    P("semext", in, sizeof in);
    P("semext2", want, sizeof want);
    check("sem-extensao", next_free_name(in, out, sizeof out) && strcmp(out, want) == 0);

    snprintf(in, sizeof in, "%s/a.b/semext", dir);
    snprintf(want, sizeof want, "%s/a.b/semext2", dir);
    check("ponto-so-no-diretorio", next_free_name(in, out, sizeof out) && strcmp(out, want) == 0);

    P("x.tar.app", in, sizeof in);
    P("x.tar2.app", want, sizeof want);
    check("ultima-extensao", next_free_name(in, out, sizeof out) && strcmp(out, want) == 0);

    P("pequeno.app", in, sizeof in);
    check("nao-cabe", !next_free_name(in, out, strlen(in) + 1));

    for (int i = 2; i <= 99; i++) {
        char n[32];
        snprintf(n, sizeof n, "cheio%d.app", i);
        touch(n, "x");
    }
    P("cheio.app", in, sizeof in);
    check("todos-ocupados", !next_free_name(in, out, sizeof out));

    char tmp[256], fin[256];
    touch("tmp1", "novo");
    P("tmp1", tmp, sizeof tmp);
    P("final1.app", fin, sizeof fin);
    check("commit-livre", commit_output(tmp, fin) == CommitResult::Ok);
    check("commit-moveu", !exists("tmp1") && content_is("final1.app", "novo"));

    touch("tmp2", "outro");
    touch("final2.app", "antigo");
    P("tmp2", tmp, sizeof tmp);
    P("final2.app", fin, sizeof fin);
    check("commit-existente", commit_output(tmp, fin) == CommitResult::Exists);
    check("commit-nao-sobrescreveu", content_is("final2.app", "antigo") && content_is("tmp2", "outro"));

    P("tmp3", tmp, sizeof tmp);
    P("final3.app", fin, sizeof fin);
    check("commit-tmp-ausente", commit_output(tmp, fin) == CommitResult::Failed && !exists("final3.app"));

    touch("tmp4", "x");
    P("tmp4", tmp, sizeof tmp);
    P("final4.app", fin, sizeof fin);
    {
        const int sl = symlink("/nao/existe", fin);
        (void)sl;
        check("commit-symlink-no-destino", commit_output(tmp, fin) == CommitResult::Exists && exists("tmp4"));
    }

    char cmd[128];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    const int rc = system(cmd);
    (void)rc;

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
