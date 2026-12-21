// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "scan.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "tmpdir.h"

static int failures = 0;
static char root[64];
static ScanResult R;

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static void path_of(const char* rel, char* out, size_t cap) {
    snprintf(out, cap, "%s/%s", root, rel);
}

static void mkparents(const char* rel) {
    char p[512];
    path_of(rel, p, sizeof p);
    for (char* s = p + strlen(root) + 1; *s; s++) {
        if (*s == '/') {
            *s = 0;
            mkdir(p, 0755);
            *s = '/';
        }
    }
}

static void put(const char* rel, const char* content, mode_t mode) {
    mkparents(rel);
    char p[512];
    path_of(rel, p, sizeof p);
    const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        const ssize_t w = write(fd, content, strlen(content));
        (void)w;
        close(fd);
    }
    chmod(p, mode);
}

static void put_dir(const char* rel) {
    mkparents(rel);
    char p[512];
    path_of(rel, p, sizeof p);
    mkdir(p, 0755);
}

static const char* manifest(const char* exec, const char* icon) {
    static char m[1024];
    snprintf(m, sizeof m,
             "format = 1\nid = \"br.exemplo.app\"\nname = \"Calculator\"\n"
             "version = \"1.0.0\"\narchitecture = \"aarch64\"\ntype = \"app\"\n"
             "api_min = 1\napi_target = 1\ncategory = \"tools\"\n"
             "executable = \"%s\"\n%s%s%slicense = \"MIT\"\n",
             exec, icon ? "icon = \"" : "", icon ? icon : "", icon ? "\"\n" : "");
    return m;
}

// Pasta nova com a base valida.
static void fresh() {
    char cmd[128];
    if (root[0]) {
        snprintf(cmd, sizeof cmd, "rm -rf %s", root);
        const int rc = system(cmd);
        (void)rc;
    }
    tmp_template(root, sizeof root, "scanXXXXXX");
    if (!mkdtemp(root)) { printf("mkdtemp falhou\n"); exit(1); }
    put("manifest", manifest("bin/calc", "icon.png"), 0644);
    put("bin/calc", "ELF", 0755);
    put("icon.png", "PNG", 0644);
}

static bool has(const char* path_frag, const char* msg_frag) {
    for (uint32_t i = 0; i < R.problems_kept; i++) {
        if ((!path_frag || strstr(R.problems[i].path, path_frag)) &&
            (!msg_frag || strstr(R.problems[i].msg, msg_frag)))
            return true;
    }
    return false;
}

static void run() { scan_dir(root, &R); }

static void expect(const char* name, uint32_t total, const char* pf, const char* mf) {
    run();
    const bool ok = R.problem_total == total && (!mf || has(pf, mf));
    if (ok) printf("ok %s\n", name);
    else {
        printf("FALHOU %s: total=%u (esperado %u)\n", name, R.problem_total, total);
        for (uint32_t i = 0; i < R.problems_kept && i < 5; i++)
            printf("   %s: %s\n", R.problems[i].path, R.problems[i].msg);
        failures++;
    }
    scan_free(&R);
}

int main() {
    // arvore valida
    fresh();
    put("data/x.txt", "x", 0644);
    put_dir("emptydir");
    put("a-b", "1", 0644);
    put("a/b", "2", 0644);
    run();
    check("valida-sem-problemas", R.problem_total == 0);
    check("valida-5-arquivos-1-dir", R.entry_count == 6);
    if (R.entry_count == 6) {
        static const char* want[6] = {"a-b", "a/b", "bin/calc", "data/x.txt", "emptydir", "icon.png"};
        bool same = true;
        for (int i = 0; i < 6; i++) same = same && strcmp(R.entries[i].path, want[i]) == 0;
        check("ordem-por-bytes", same);
        check("dir-vazio", R.entries[4].type == kTypeDir && R.entries[4].mode == 1 &&
                               R.entries[4].size == 0);
        check("modos", R.entries[2].mode == 1 && R.entries[5].mode == 0 && R.entries[5].size == 3);
        bool no_manifest = true;
        for (uint32_t i = 0; i < R.entry_count; i++)
            no_manifest = no_manifest && strcmp(R.entries[i].path, "manifest") != 0;
        check("manifest-fora-da-tabela", no_manifest);
    }
    check("manifest-lido", R.manifest_size > 0 && strcmp(R.parsed.id, "br.exemplo.app") == 0);
    scan_free(&R);

    // barra final na raiz
    {
        char r2[80];
        snprintf(r2, sizeof r2, "%s/", root);
        const bool ok = scan_dir(r2, &R);
        check("raiz-com-barra", ok);
        scan_free(&R);
    }

    // problemas, um por pasta
    fresh();
    {
        char p[512];
        path_of("link", p, sizeof p);
        if (symlink("bin/calc", p) != 0) printf("symlink falhou\n");
    }
    expect("symlink", 1, "link", "symlink");

    fresh();
    if (getenv("RUN_HARDLINK")) {
        char a[512], b[512];
        path_of("icon.png", a, sizeof a);
        path_of("icon2.png", b, sizeof b);
        if (link(a, b) == 0) expect("hardlink-conta-os-dois", 2, "icon", "hardlink");
        else printf("pulado hardlink (link falhou)\n");
    } else {
        printf("pulado hardlink (use RUN_HARDLINK=1 fora do proot)\n");
    }

    fresh(); put("x600", "x", 0600);
    expect("modo-0600", 1, "x600", "modo");
    fresh(); put("x666", "x", 0666);
    expect("modo-0666", 1, "x666", "modo");
    fresh(); put("x744", "x", 0744);
    expect("modo-0744", 1, "x744", "modo");
    fresh(); put("xsuid", "x", 04755);
    expect("setuid", 1, "xsuid", "setuid");

    fresh();
    {
        char p[512];
        path_of("fifo", p, sizeof p);
        mkfifo(p, 0644);
    }
    expect("fifo", 1, "fifo", "especial");

    fresh(); put("Foo.txt", "x", 0644);
    expect("nome-maiuscula", 1, "Foo.txt", "nome");
    fresh(); put("caf\xC3\xA9.txt", "x", 0644);
    expect("nome-acento", 1, "caf", "nome");
    fresh(); put("a b", "x", 0644);
    expect("nome-espaco", 1, "a b", "nome");

    fresh();
    {
        char longp[200];
        strcpy(longp, "d/");
        for (int i = 0; i < 126; i++) strcat(longp, "a");  // 2 + 126 = 128: cabe
        put(longp, "x", 0644);
    }
    run();
    check("caminho-128-cabe", R.problem_total == 0);
    scan_free(&R);
    fresh();
    {
        char longp[200];
        strcpy(longp, "d/");
        for (int i = 0; i < 127; i++) strcat(longp, "a");  // 129
        put(longp, "x", 0644);
    }
    expect("caminho-129", 1, "d/", "128");

    // manifest
    fresh();
    {
        char p[512];
        path_of("manifest", p, sizeof p);
        unlink(p);
    }
    expect("manifest-ausente", 1, "manifest", "ausente");
    fresh();
    {
        char p[512];
        path_of("manifest", p, sizeof p);
        unlink(p);
        mkdir(p, 0755);
    }
    expect("manifest-e-diretorio", 1, "manifest", "regular");
    fresh();
    {
        char p[512];
        path_of("manifest", p, sizeof p);
        unlink(p);
        if (symlink("icon.png", p) != 0) printf("symlink falhou\n");
    }
    expect("manifest-symlink", 1, "manifest", "regular");
    fresh(); put("manifest", "format = 2\n", 0644);
    expect("manifest-invalido", 1, "manifest", "linha 1");
    fresh(); put("manifest", "", 0644);
    expect("manifest-vazio", 1, "manifest", "vazio");

    // conferencia cruzada
    fresh();
    {
        char p[512];
        path_of("bin/calc", p, sizeof p);
        unlink(p);
    }
    expect("executable-ausente", 1, "bin/calc", "executable");
    fresh(); put("bin/calc", "ELF", 0644);
    expect("executable-0644", 1, "bin/calc", "executable");
    fresh();
    {
        char p[512];
        path_of("icon.png", p, sizeof p);
        unlink(p);
    }
    expect("icon-ausente", 1, "icon.png", "icon");
    fresh(); put("manifest", manifest("bin/calc", "bin/calc"), 0644);
    expect("icon-igual-ao-executable", 1, "bin/calc", "igual");

    // varios problemas de uma vez
    fresh(); put("a600", "x", 0600); put("b666", "x", 0666); put("C", "x", 0644);
    expect("lista-todos", 3, "a600", "modo");

    // limite de entradas: base tem 2 arquivos; mais 4095 = 4097 > 4096
    fresh();
    for (int i = 0; i < 4095; i++) {
        char n[32];
        snprintf(n, sizeof n, "f/%05d", i);
        put(n, "", 0644);
    }
    expect("4097-entradas", 1, "", "4096");

    // raiz inexistente
    {
        const bool ok = scan_dir("/tmp/nao-existe-xyz", &R);
        check("raiz-inexistente", !ok && R.problem_total == 1);
        scan_free(&R);
    }

    char cmd[128];
    snprintf(cmd, sizeof cmd, "rm -rf %s", root);
    const int rc = system(cmd);
    (void)rc;

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
