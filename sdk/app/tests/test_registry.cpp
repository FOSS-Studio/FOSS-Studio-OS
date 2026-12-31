// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "registry.h"

#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "tmpdir.h"

static int failures = 0;
static char root[64];

static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const char* KEY = "34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a";

static AppRecord rec(uint32_t uid, AppState st) {
    AppRecord r;
    memset(&r, 0, sizeof r);
    r.uid = uid;
    r.version[0] = 1; r.version[1] = 2; r.version[2] = 3;
    memcpy(r.key_hex, KEY, 65);
    r.state = st;
    return r;
}

static void put_raw(const char* rel, const char* content) {
    char p[256];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    const int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        const ssize_t w = write(fd, content, strlen(content));
        (void)w;
        close(fd);
    }
}

static RegError read_raw(const char* content, AppRecord* out) {
    put_raw("data/system/packages/br.exemplo.app", content);
    return reg_read_app(root, "br.exemplo.app", out);
}

static const char* GOOD =
    "format = 1\nuid = 10000\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\n";

int main() {
    tmp_template(root, sizeof root, "regXXXXXX");
    if (!mkdtemp(root)) { printf("mkdtemp falhou\n"); return 1; }
    check("init", reg_init(root) == RegError::Ok);
    check("init-de-novo", reg_init(root) == RegError::Ok);

    // ids
    check("id-ok", reg_valid_id("br.exemplo.app"));
    check("id-uma-parte", !reg_valid_id("app"));
    check("id-barra", !reg_valid_id("br/exemplo.app"));
    check("id-ponto-ponto", !reg_valid_id("..") && !reg_valid_id("br..app"));
    check("id-maiuscula", !reg_valid_id("Br.exemplo.app"));
    check("id-hifen", !reg_valid_id("br.meu-app.x"));

    // ida e volta
    AppRecord out;
    check("nao-existe", reg_read_app(root, "br.exemplo.app", &out) == RegError::NotFound);
    check("grava", reg_write_app(root, "br.exemplo.app", rec(10000, AppState::Installed)) == RegError::Ok);
    check("le", reg_read_app(root, "br.exemplo.app", &out) == RegError::Ok &&
                    out.uid == 10000 && out.version[0] == 1 && out.version[1] == 2 &&
                    out.version[2] == 3 && strcmp(out.key_hex, KEY) == 0 &&
                    out.state == AppState::Installed);
    {
        char p[256], buf[512] = {0};
        snprintf(p, sizeof p, "%s/data/system/packages/br.exemplo.app", root);
        const int fd = open(p, O_RDONLY);
        const ssize_t n = read(fd, buf, sizeof buf - 1);
        close(fd);
        check("forma-canonica", n > 0 && strcmp(buf, GOOD) == 0);
        struct stat st;
        check("sem-temporario", stat(p, &st) == 0);
        snprintf(p, sizeof p, "%s/data/system/packages/.tmp-%d", root, int(getpid()));
        check("temporario-removido", stat(p, &st) != 0);
    }
    check("sobrescreve", reg_write_app(root, "br.exemplo.app", rec(10000, AppState::Removed)) == RegError::Ok &&
                             reg_read_app(root, "br.exemplo.app", &out) == RegError::Ok &&
                             out.state == AppState::Removed);

    // gravacao recusa o que e invalido
    {
        AppRecord r = rec(9999, AppState::Installed);
        check("uid-abaixo", reg_write_app(root, "br.exemplo.app", r) == RegError::BadArg);
        r = rec(20000, AppState::Installed);
        check("uid-acima", reg_write_app(root, "br.exemplo.app", r) == RegError::BadArg);
        r = rec(10000, AppState::Installed);
        r.key_hex[3] = 'G';
        check("chave-invalida", reg_write_app(root, "br.exemplo.app", r) == RegError::BadArg);
        r = rec(10000, AppState::Installed);
        r.key_hex[3] = 'A';
        check("chave-maiuscula", reg_write_app(root, "br.exemplo.app", r) == RegError::BadArg);
        r = rec(10000, AppState::Installed);
        r.version[1] = 2026811;
        check("versao-acima", reg_write_app(root, "br.exemplo.app", r) == RegError::BadArg);
        check("id-invalido", reg_write_app(root, "../x", rec(10000, AppState::Installed)) == RegError::BadArg);
        check("leitura-id-invalido", reg_read_app(root, "a/b.c", &out) == RegError::BadArg);
    }

    // leitura recusa tudo que nao for a forma canonica
    check("good-aceito", read_raw(GOOD, &out) == RegError::Ok);
    check("vazio", read_raw("", &out) == RegError::Corrupt);
    check("sem-lf-final", read_raw("format = 1\nuid = 10000\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"", &out) == RegError::Corrupt);
    check("format-2", read_raw("format = 2\nuid = 10000\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\n", &out) == RegError::Corrupt);
    check("uid-9999", read_raw("format = 1\nuid = 9999\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\n", &out) == RegError::Corrupt);
    check("uid-zero-esq", read_raw("format = 1\nuid = 010000\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\n", &out) == RegError::Corrupt);
    check("ordem-trocada", read_raw("format = 1\nversion = \"1.2.3\"\nuid = 10000\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\n", &out) == RegError::Corrupt);
    check("estado-desconhecido", read_raw("format = 1\nuid = 10000\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"x\"\n", &out) == RegError::Corrupt);
    check("chave-curta", read_raw("format = 1\nuid = 10000\nversion = \"1.2.3\"\nkey = \"34ada0\"\nstate = \"installed\"\n", &out) == RegError::Corrupt);
    check("versao-duas-partes", read_raw("format = 1\nuid = 10000\nversion = \"1.2\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\n", &out) == RegError::Corrupt);
    check("linha-extra", read_raw("format = 1\nuid = 10000\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\nx = 1\n", &out) == RegError::Corrupt);
    check("sem-espaco", read_raw("format=1\nuid = 10000\nversion = \"1.2.3\"\nkey = \"34ada0c2f33f58d20085ec927246060e2b48f34314760717a8140b0374c9bd5a\"\nstate = \"installed\"\n", &out) == RegError::Corrupt);

    // delete
    check("apaga", reg_delete_app(root, "br.exemplo.app") == RegError::Ok &&
                       reg_read_app(root, "br.exemplo.app", &out) == RegError::NotFound);
    check("apaga-inexistente", reg_delete_app(root, "br.exemplo.app") == RegError::Ok);
    check("apaga-id-invalido", reg_delete_app(root, "../x") == RegError::BadArg);

    // next-uid
    uint32_t u = 0;
    check("uid-primeiro", reg_reserve_uid(root, &u) == RegError::Ok && u == kFirstUserUid);
    check("uid-segundo", reg_reserve_uid(root, &u) == RegError::Ok && u == kFirstUserUid + 1);
    put_raw("data/system/next-uid", "10005\n");  // registro antigo: pula a faixa do sistema
    check("uid-faixa-do-sistema", reg_reserve_uid(root, &u) == RegError::Ok && u == kFirstUserUid);
    put_raw("data/system/next-uid", "19999\n");
    check("uid-ultimo", reg_reserve_uid(root, &u) == RegError::Ok && u == 19999);
    check("uid-esgotado", reg_reserve_uid(root, &u) == RegError::NoUids);
    check("uid-esgotado-persiste", reg_reserve_uid(root, &u) == RegError::NoUids);
    put_raw("data/system/next-uid", "abc\n");
    check("next-uid-corrompido", reg_reserve_uid(root, &u) == RegError::Corrupt);
    put_raw("data/system/next-uid", "5\n");
    check("next-uid-abaixo", reg_reserve_uid(root, &u) == RegError::Corrupt);
    put_raw("data/system/next-uid", "20001\n");
    check("next-uid-acima", reg_reserve_uid(root, &u) == RegError::Corrupt);
    put_raw("data/system/next-uid", "10005");
    check("next-uid-sem-lf", reg_reserve_uid(root, &u) == RegError::Corrupt);

    // manifesto instalado: copia dos bytes verificados
    {
        static uint8_t got[kRegManifestMax + 1], big[kRegManifestMax + 2];
        size_t n = 99;
        const uint8_t bytes[] = {'f', 'o', 'r', 'm', 'a', 't', 0, 0xFF, '\n', 1, 2, 3};  // com NUL e 0xFF
        struct stat st;
        char mdir[200];
        snprintf(mdir, sizeof mdir, "%s/data/system/manifests", root);
        check("manifesto-init-cria-pasta", stat(mdir, &st) == 0 && S_ISDIR(st.st_mode));
        check("manifesto-nao-existe", reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::NotFound && n == 0);
        check("manifesto-grava", reg_write_manifest(root, "br.exemplo.app", bytes, sizeof bytes) == RegError::Ok);
        check("manifesto-le-igual", reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Ok &&
                                        n == sizeof bytes && memcmp(got, bytes, n) == 0);
        {
            char p[256];
            snprintf(p, sizeof p, "%s/br.exemplo.app", mdir);
            check("manifesto-modo-0644", stat(p, &st) == 0 && S_ISREG(st.st_mode) && (st.st_mode & 07777) == 0644 &&
                                             st.st_size == off_t(sizeof bytes));
        }
        const uint8_t outro[] = {'o', 'u', 't', 'r', 'o'};
        check("manifesto-troca", reg_write_manifest(root, "br.exemplo.app", outro, sizeof outro) == RegError::Ok &&
                                     reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Ok &&
                                     n == sizeof outro && memcmp(got, outro, n) == 0);
        {
            int cnt = 0;
            DIR* d = opendir(mdir);
            while (d) { struct dirent* e = readdir(d); if (!e) break; if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) cnt++; }
            if (d) closedir(d);
            check("manifesto-sem-sobra-de-temporario", cnt == 1);
        }
        memset(big, 'x', sizeof big);
        check("manifesto-tamanho-maximo", reg_write_manifest(root, "br.exemplo.app", big, kRegManifestMax) == RegError::Ok &&
                                              reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Ok &&
                                              n == kRegManifestMax);
        check("manifesto-maximo-mais-1-recusado", reg_write_manifest(root, "br.exemplo.app", big, kRegManifestMax + 1) == RegError::BadArg &&
                                                      reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Ok &&
                                                      n == kRegManifestMax);
        check("manifesto-vazio-recusado", reg_write_manifest(root, "br.exemplo.app", outro, 0) == RegError::BadArg &&
                                              reg_write_manifest(root, "br.exemplo.app", nullptr, 5) == RegError::BadArg);
        check("manifesto-id-invalido", reg_write_manifest(root, "../x", outro, sizeof outro) == RegError::BadArg &&
                                           reg_write_manifest(root, "Br.exemplo.app", outro, sizeof outro) == RegError::BadArg &&
                                           reg_read_manifest(root, "../x", got, sizeof got, &n) == RegError::BadArg &&
                                           reg_delete_manifest(root, "../x") == RegError::BadArg);
        check("manifesto-cap-pequena", reg_read_manifest(root, "br.exemplo.app", got, kRegManifestMax, &n) == RegError::BadArg);
        // arquivo estranho no lugar: corrompido, nunca "nao existe"
        char p[256];
        snprintf(p, sizeof p, "%s/br.exemplo.app", mdir);
        unlink(p);
        put_raw("data/system/manifests/br.exemplo.app", "");
        check("manifesto-arquivo-vazio-corrompido", reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Corrupt && n == 0);
        {
            const int fd = open(p, O_WRONLY | O_TRUNC);
            const ssize_t w = fd >= 0 ? write(fd, big, kRegManifestMax + 1) : -1;
            (void)w;
            if (fd >= 0) close(fd);
        }
        check("manifesto-arquivo-grande-corrompido", reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Corrupt);
        unlink(p);
        mkdir(p, 0755);
        check("manifesto-diretorio-corrompido", reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Corrupt);
        rmdir(p);
        put_raw("data/system/manifests/alvo.txt", "x");
        {
            char alvo[256];
            snprintf(alvo, sizeof alvo, "%s/alvo.txt", mdir);
            const int sl = symlink(alvo, p);
            check("manifesto-link-recusado", sl == 0 && reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::Corrupt);
            unlink(alvo);
        }
        unlink(p);
        check("manifesto-escrita-troca-link", reg_write_manifest(root, "br.exemplo.app", outro, sizeof outro) == RegError::Ok);
        check("manifesto-apaga", reg_delete_manifest(root, "br.exemplo.app") == RegError::Ok &&
                                     reg_read_manifest(root, "br.exemplo.app", got, sizeof got, &n) == RegError::NotFound);
        check("manifesto-apaga-de-novo", reg_delete_manifest(root, "br.exemplo.app") == RegError::Ok);
    }

    // trava: um processo filho tenta pegar enquanto seguramos
    int fd = -1;
    check("trava", reg_lock(root, &fd) == RegError::Ok && fd >= 0);
    const pid_t pid = fork();
    if (pid == 0) {
        int f2 = -1;
        _exit(reg_lock(root, &f2) == RegError::Busy ? 0 : 1);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    check("trava-ocupada", WIFEXITED(status) && WEXITSTATUS(status) == 0);
    reg_unlock(fd);
    check("trava-solta", reg_lock(root, &fd) == RegError::Ok);
    reg_unlock(fd);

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
