// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// worker_install / worker_remove com o filho decodificador de verdade (seccomp ligado). Como root
// tambem prova a troca de uid do filho (1004) e o chown de data/<id>.
#include "fixture.h"
#include "install.h"
#include "worker.h"

#include <dirent.h>
#include <errno.h>
#include <sys/stat.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static int open_ro(const char* p) { return open(p, O_RDONLY | O_CLOEXEC); }

static InstMsg install(const WorkerConfig& cfg, const char* pkg, uint32_t flags = 0) {
    InstMsg r;
    const int fd = open_ro(pkg);
    worker_install(cfg, fd, flags, &r);
    close(fd);
    return r;
}

static bool exists(const char* root, const char* rel) {
    char p[500];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    struct stat st;
    return lstat(p, &st) == 0;
}

int main() {
    Fixture fx;
    if (!fx.init()) { printf("FALHOU init\n"); return 1; }
    char v1[300], v2[300], v0[300], tiny[300], other[300];
    check("monta-pacotes", fx.make_pkg("br.exemplo.app", "1.0.0", 1, 300, v1, sizeof v1) &&
                               fx.make_pkg("br.exemplo.app", "1.1.0", 2, 10, v2, sizeof v2) &&
                               fx.make_pkg("br.exemplo.app", "0.9.0", 3, 10, v0, sizeof v0) &&
                               fx.make_pkg("br.exemplo.tiny", "1.0.0", 4, 0, tiny, sizeof tiny) &&
                               fx.make_pkg("br.exemplo.outro", "1.0.0", 5, 70, other, sizeof other));
    const bool root_user = getuid() == 0;
    char root[300];
    fx.new_root(root, sizeof root);
    WorkerConfig cfg;
    cfg.root = root;
    cfg.do_chown = root_user;
    cfg.decoder_uid = root_user ? 1004 : 0;
    cfg.decoder_gid = cfg.decoder_uid;
    if (FX_LAX_CHILD) { cfg.seccomp = false; cfg.decoder_as_limit = 0; }

    InstMsg r = install(cfg, v1);
    if (r.code != kInstOk) printf("# primeira instalacao: code=%u lib=%u texto=[%s]\n", unsigned(r.code), unsigned(r.lib), r.text);
    check("instala", r.code == kInstOk && r.uid >= 10000 && r.updated == 0);
    const uint32_t uid = r.uid;
    check("registro-tem-o-app", fx_uid_of(root, "br.exemplo.app") == uid);
    check("arquivos-no-lugar", exists(root, "apps/br.exemplo.app"));
    {
        char p[500];
        snprintf(p, sizeof p, "%s/data/br.exemplo.app", root);
        struct stat st;
        check("pasta-de-dados-0700", lstat(p, &st) == 0 && S_ISDIR(st.st_mode) && (st.st_mode & 07777) == 0700);
        if (root_user) check("pasta-de-dados-do-uid-do-app", st.st_uid == uid && st.st_gid == uid);
    }

    r = install(cfg, v1);
    check("mesma-versao-recusada", r.code == kInstFailed && r.lib == uint32_t(InstallError::AlreadyInstalled) && r.text[0]);
    r = install(cfg, v0);
    check("versao-menor-sem-flag-recusada", r.code == kInstFailed && r.lib == uint32_t(InstallError::DowngradeNeedsFlag));
    r = install(cfg, v0, kInstFlagDowngrade);
    check("versao-menor-com-flag", r.code == kInstOk && r.updated == 1 && r.uid == uid);
    r = install(cfg, v2);
    check("atualiza-mantem-o-uid", r.code == kInstOk && r.updated == 1 && r.uid == uid);
    {
        char p[500];
        snprintf(p, sizeof p, "%s/data/br.exemplo.app", root);
        struct stat st;
        check("atualizacao-mantem-a-pasta-de-dados", lstat(p, &st) == 0 && S_ISDIR(st.st_mode) && (!root_user || st.st_uid == uid));
    }

    // pacote pequeno (um chunk) e um segundo app
    r = install(cfg, tiny);
    check("pacote-minimo", r.code == kInstOk && r.uid != uid);
    r = install(cfg, other);
    check("segundo-app-uid-novo", r.code == kInstOk && r.uid != uid);

    // prova de que a descompressao e do filho: com o filho fora do ar, a instalacao nao acontece
    {
        char root4[300];
        fx.new_root(root4, sizeof root4);
        WorkerConfig c4 = cfg;
        c4.root = root4;
        c4.test_child_abort = true;
        InstMsg x = install(c4, other);
        check("sem-filho-a-instalacao-falha", x.code == kInstFailed && fx_uid_of(root4, "br.exemplo.outro") == 0 && !exists(root4, "data/br.exemplo.outro"));
    }

    // pedidos invalidos
    {
        int pp[2];
        if (pipe(pp) != 0) return 1;
        InstMsg x;
        worker_install(cfg, pp[0], 0, &x);
        check("pipe-recusado", x.code == kInstBadRequest);
        close(pp[0]);
        close(pp[1]);
        const int fdw = open(v1, O_RDWR);
        worker_install(cfg, fdw, 0, &x);
        check("arquivo-aberto-para-escrita-recusado", x.code == kInstBadRequest);
        close(fdw);
        char empty[300];
        snprintf(empty, sizeof empty, "%s/vazio.app", fx.base);
        Fixture::wr(empty, "", 0, 0644);
        x = install(cfg, empty);
        check("arquivo-vazio-recusado", x.code == kInstBadRequest);
        const int fdd = open(fx.base, O_RDONLY);
        worker_install(cfg, fdd, 0, &x);
        check("pasta-recusada", x.code == kInstBadRequest);
        close(fdd);
        char junk[300];
        snprintf(junk, sizeof junk, "%s/lixo.app", fx.base);
        Fixture::wr(junk, "isto nao e um pacote isto nao e um pacote isto nao e um pacote isto nao e um pacote", 80, 0644);
        x = install(cfg, junk);
        check("lixo-nao-e-pacote", x.code == kInstFailed && x.lib == uint32_t(InstallError::BadPackage));
    }

    // adulterado: um byte dentro de um chunk (assinatura do indice continua valida; o SHA-256 pega)
    {
        char bad[300];
        snprintf(bad, sizeof bad, "%s/adulterado.app", fx.base);
        char c[700];
        snprintf(c, sizeof c, "cp %s %s", other, bad);
        if (system(c) != 0) printf("cp falhou\n");
        struct stat st;
        stat(bad, &st);
        const int fd = open(bad, O_RDWR);
        uint8_t b = 0;
        const off_t off = 200;  // dentro dos dados? o manifesto/indice vem antes; usa o meio do arquivo
        const off_t pos = st.st_size / 2 + off;
        if (pread(fd, &b, 1, pos) != 1) printf("pread falhou\n");
        b ^= 0xFF;
        if (pwrite(fd, &b, 1, pos) != 1) printf("pwrite falhou\n");
        close(fd);
        char root2[300];
        fx.new_root(root2, sizeof root2);
        WorkerConfig c2 = cfg;
        c2.root = root2;
        InstMsg x = install(c2, bad);
        check("byte-adulterado-recusado", x.code == kInstFailed && x.lib != 0);
        check("adulterado-nao-deixa-app-nem-pasta-de-dados", !exists(root2, "data/br.exemplo.outro") && fx_uid_of(root2, "br.exemplo.outro") == 0);
        char st_dir[500];
        snprintf(st_dir, sizeof st_dir, "%s/data/system/staging", root2);
        int left = 0;
        if (DIR* d = opendir(st_dir)) {
            while (struct dirent* e = readdir(d))
                if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) left++;
            closedir(d);
        }
        check("adulterado-nao-deixa-staging", left == 0);
    }

    // remover
    r = InstMsg();
    worker_remove(cfg, "br.exemplo.tiny", kInstFlagKeepData, &r);
    check("remove-mantendo-dados", r.code == kInstOk && exists(root, "data/br.exemplo.tiny") && !exists(root, "apps/br.exemplo.tiny/current"));
    worker_remove(cfg, "br.exemplo.outro", 0, &r);
    check("remove-apaga-tudo", r.code == kInstOk && !exists(root, "data/br.exemplo.outro") && !exists(root, "apps/br.exemplo.outro") && fx_uid_of(root, "br.exemplo.outro") == 0);
    worker_remove(cfg, "br.exemplo.nunca", 0, &r);
    check("remove-inexistente", r.code == kInstFailed && r.text[0]);
    worker_remove(cfg, "Maiuscula/..", 0, &r);
    check("remove-id-invalido", r.code == kInstBadRequest);
    if (root_user) {
        // dados do app dentro de uma pasta 0700 do uid dele: so o dac_override do installd apaga
        char p[500];
        snprintf(p, sizeof p, "%s/data/br.exemplo.app/notas.txt", root);
        Fixture::wr(p, "dados do app", 12, 0600);
        if (chown(p, uid, uid) != 0) printf("chown falhou\n");
        worker_remove(cfg, "br.exemplo.app", 0, &r);
        check("remove-apaga-dados-do-uid-do-app", r.code == kInstOk && !exists(root, "data/br.exemplo.app"));
    }

    // gancho da pasta de dados: nao segue link e recusa o que nao e pasta
    {
        char root3[300];
        fx.new_root(root3, sizeof root3);
        char p[500];
        snprintf(p, sizeof p, "%s/data/br.exemplo.tiny", root3);
        if (symlink("/etc", p) != 0) printf("symlink falhou\n");
        WorkerConfig c3 = cfg;
        c3.root = root3;
        InstMsg x = install(c3, tiny);
        check("pasta-de-dados-e-link-recusa", x.code == kInstFailed && x.lib == uint32_t(InstallError::Io) && fx_uid_of(root3, "br.exemplo.tiny") == 0);
    }

    // /data temporario no lugar de um disco com erro: nada e instalado
    {
        char root5[300], p[500];
        fx.new_root(root5, sizeof root5);
        snprintf(p, sizeof p, "%s/data", root5);
        mkdir(p, 0755);
        snprintf(p, sizeof p, "%s/data/.disk-error", root5);
        Fixture::wr(p, "", 0, 0644);
        WorkerConfig c5 = cfg;
        c5.root = root5;
        InstMsg x = install(c5, tiny);
        check("disco-com-erro-nao-instala", x.code == kInstInternal && strstr(x.text, "disco de dados") && !exists(root5, "apps/br.exemplo.tiny"));
    }

    fx.cleanup();
    if (failures) printf("%d teste(s) falharam\n", failures);
    else printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
