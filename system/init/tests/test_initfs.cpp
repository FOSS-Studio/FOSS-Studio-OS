// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// RealInitFs::change_owner_tree no disco de verdade. Trocar o dono exige root: sem root so
// conferimos o que nao exige (pasta inexistente, pasta que ja e do uid).
#include "initfs.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static void touch(const char* p) { close(open(p, O_WRONLY | O_CREAT, 0644)); }
static bool owned_by(const char* p, uid_t u) {
    struct stat st;
    return lstat(p, &st) == 0 && st.st_uid == u;
}

int main() {
    char root[200];
    const char* t = getenv("TMPDIR");
    snprintf(root, sizeof root, "%s/initfsXXXXXX", t && *t ? t : "/tmp");
    if (!mkdtemp(root)) {
        printf("FALHOU mkdtemp\n");
        return 1;
    }
    char a[300], b[300], c[300], l[300];
    snprintf(a, sizeof a, "%s/a", root);
    snprintf(b, sizeof b, "%s/a/b", root);
    snprintf(c, sizeof c, "%s/a/b/arq", root);
    snprintf(l, sizeof l, "%s/a/elo", root);
    mkdir(a, 0755);
    mkdir(b, 0755);
    touch(c);
    if (symlink("/etc/passwd", l) != 0) printf("symlink falhou\n");

    RealInitFs fs;
    check("arvore-inexistente", fs.change_owner_tree("/nao/existe/xyz", 1003, 1003) == ENOENT);
    check("arvore-do-proprio-uid-nao-mexe", fs.change_owner_tree(a, getuid(), getgid()) == 0);

    if (getuid() == 0) {
        check("arvore-troca-tudo", fs.change_owner_tree(a, 1003, 1003) == 0 && owned_by(a, 1003) && owned_by(b, 1003) && owned_by(c, 1003));
        check("arvore-nao-segue-link", owned_by(l, 1003) && owned_by("/etc/passwd", 0));
        touch(c);
        check("arvore-ja-do-uid-nao-percorre", chown(c, 4242, 4242) == 0 && fs.change_owner_tree(a, 1003, 1003) == 0 && owned_by(c, 4242));
    } else {
        printf("ok sem-root-trocar-dono-fica-para-o-teste-como-root\n");
    }

    char cmd[400];
    snprintf(cmd, sizeof cmd, "rm -r %s", root);
    if (system(cmd) != 0) printf("limpeza falhou\n");
    if (failures) printf("%d teste(s) falharam\n", failures);
    else printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
