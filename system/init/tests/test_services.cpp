// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "services.h"

#include <linux/capability.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static UidTable uids;
static ServiceTable T;

static SvcError parse(const std::string& text, size_t* line = nullptr) {
    size_t l = 0;
    const SvcError e = services_parse(text.data(), text.size(), uids, &T, &l);
    if (line) *line = l;
    return e;
}
static bool is(const std::string& text, SvcError want) {
    size_t l = 0;
    const SvcError e = parse(text, &l);
    return e == want && T.n == 0;
}

int main() {
    const char* ut = "init 0\ndds 1000\nappsd 1002\ninstalld 1003\nspawnd 1010\n";
    check("uids-prontos", uid_table_parse(ut, strlen(ut), &uids, nullptr) == UidTabError::Ok);

    {  // uma linha completa
        const SvcError e = parse("spawnd caps=setuid,setgid nofile=32768 delegate=fso -- /system/spawnd/spawnd / /sys/fs/cgroup/fso /dev/socket/spawnd\n");
        check("completa-ok", e == SvcError::Ok && T.n == 1);
        const ServiceSpec& s = T.s[0];
        check("completa-nome-uid-gid", strcmp(s.name, "spawnd") == 0 && s.uid == 1010 && s.gid == 1010 && !s.root);
        check("completa-caps", s.caps == ((uint64_t(1) << CAP_SETUID) | (uint64_t(1) << CAP_SETGID)));
        check("completa-nofile-delegate", s.nofile == 32768 && strcmp(s.delegate, "fso") == 0);
        check("completa-argv", s.argc == 4 && strcmp(s.argv[0], "/system/spawnd/spawnd") == 0 && strcmp(s.argv[1], "/") == 0 &&
                                   strcmp(s.argv[3], "/dev/socket/spawnd") == 0);
        check("completa-sem-tty-nem-dev", s.tty[0] == 0 && s.ndev == 0);
    }
    {  // dds com dev
        check("dev-ok", parse("dds dev=/dev/fb0,/dev/input/event0 -- /system/dds/dds\n") == SvcError::Ok);
        check("dev-lista", T.s[0].ndev == 2 && strcmp(T.s[0].dev[0], "/dev/fb0") == 0 && strcmp(T.s[0].dev[1], "/dev/input/event0") == 0 &&
                               T.s[0].uid == 1000 && T.s[0].caps == 0 && T.s[0].nofile == 0);
    }
    {  // root
        check("root-ok", parse("shell root tty=/dev/ttyAMA0 -- /bin/sh\n") == SvcError::Ok);
        check("root-uid-0-sem-tabela", T.s[0].root && T.s[0].uid == 0 && T.s[0].gid == 0 && strcmp(T.s[0].tty, "/dev/ttyAMA0") == 0);
        check("root-com-caps-recusa", is("shell root caps=kill -- /bin/sh\n", SvcError::BadOption));
        check("root-com-delegate-recusa", is("shell root delegate=fso -- /bin/sh\n", SvcError::BadOption));
        check("root-repetido-recusa", is("shell root root -- /bin/sh\n", SvcError::BadOption));
    }
    {  // uid da tabela
        check("fora-de-etc-uids", is("naoexiste -- /bin/x\n", SvcError::NoUid));
        check("uid-0-sem-root", is("init -- /bin/x\n", SvcError::BadUid));
    }
    {  // formato
        check("sem-dois-tracos", is("dds /bin/x\n", SvcError::BadLine));
        check("poucos-tokens", is("dds --\n", SvcError::BadLine));
        check("sem-executavel", is("dds -- \n", SvcError::BadLine) && is("dds root --\n", SvcError::BadExe));
        check("executavel-relativo", is("dds -- bin/x\n", SvcError::BadExe));
        check("executavel-com-ponto-ponto", is("dds -- /bin/../x\n", SvcError::BadExe));
        check("executavel-com-barra-dupla", is("dds -- /bin//x\n", SvcError::BadExe));
        check("executavel-barra-no-fim", is("dds -- /bin/x/\n", SvcError::BadExe));
        check("argumento-com-controle", is(std::string("dds -- /bin/x a\x01") + "b\n", SvcError::BadLine));
        check("nome-maiusculo", is("Dds -- /bin/x\n", SvcError::BadName));
        check("nome-com-ponto", is("d.ds -- /bin/x\n", SvcError::BadName));
        check("nome-repetido", is("dds -- /bin/x\ndds -- /bin/y\n", SvcError::DupName));
        check("tab-e-crlf-e-comentario", parse("# tudo\r\n\r\n  dds\t--\t/bin/x  # fim\r\n") == SvcError::Ok && T.n == 1 && T.s[0].argc == 1);
        check("so-comentarios-e-vazias", parse("# a\n\n   \n") == SvcError::Ok && T.n == 0);
        check("sem-newline-no-fim", parse("dds -- /bin/x") == SvcError::Ok && T.n == 1);
        check("argumentos-demais", is("dds -- /bin/x 1 2 3 4 5 6 7 8\n", SvcError::TooManyArgs));
        check("argumentos-no-limite", parse("dds -- /bin/x 1 2 3 4 5 6 7\n") == SvcError::Ok && T.s[0].argc == 8);
        check("tokens-demais", is("dds a1=1 a2=2 a3=3 a4=4 a5=5 a6=6 a7=7 a8=8 a9=9 b1=1 b2=2 b3=3 b4=4 b5=5 b6=6 b7=7 b8=8 b9=9 c1=1 c2=2 c3=3 c4=4 -- /bin/x\n", SvcError::TooManyArgs));
        check("linha-longa-demais", is("dds -- /bin/x " + std::string(1100, 'a') + "\n", SvcError::BadLine));
        check("argumento-longo-demais", is("dds -- /bin/x " + std::string(256, 'a') + "\n", SvcError::BadExe) ||
                                              is("dds -- /bin/x " + std::string(256, 'a') + "\n", SvcError::BadLine));
    }
    {  // opcoes
        check("opcao-desconhecida", is("dds foo=1 -- /bin/x\n", SvcError::BadOption));
        check("opcao-sem-valor", is("dds caps -- /bin/x\n", SvcError::BadOption));
        check("opcao-repetida", is("dds nofile=1 nofile=2 -- /bin/x\n", SvcError::BadOption));
        check("opcao-depois-dos-tracos-e-argumento", parse("dds -- /bin/x caps=setuid\n") == SvcError::Ok && T.s[0].caps == 0 && T.s[0].argc == 2);
        check("cap-desconhecida", is("dds caps=sys_admin -- /bin/x\n", SvcError::BadCap));
        check("cap-vazia", is("dds caps= -- /bin/x\n", SvcError::BadCap) && is("dds caps=setuid,,kill -- /bin/x\n", SvcError::BadCap));
        check("cap-kill", parse("dds caps=kill -- /bin/x\n") == SvcError::Ok && T.s[0].caps == (uint64_t(1) << CAP_KILL));
        check("cap-repetida-vale-uma", parse("dds caps=kill,kill -- /bin/x\n") == SvcError::Ok && T.s[0].caps == (uint64_t(1) << CAP_KILL));
        check("nofile-zero", is("dds nofile=0 -- /bin/x\n", SvcError::BadNofile));
        check("nofile-zero-a-esquerda", is("dds nofile=0123 -- /bin/x\n", SvcError::BadNofile));
        check("nofile-letra", is("dds nofile=12a -- /bin/x\n", SvcError::BadNofile));
        check("nofile-grande-demais", is("dds nofile=1048577 -- /bin/x\n", SvcError::BadNofile));
        check("nofile-10-digitos", is("dds nofile=1234567890 -- /bin/x\n", SvcError::BadNofile));
        check("nofile-maximo", parse("dds nofile=1048576 -- /bin/x\n") == SvcError::Ok && T.s[0].nofile == 1048576);
        check("dev-fora-de-dev", is("dds dev=/etc/passwd -- /bin/x\n", SvcError::BadDev));
        check("dev-com-ponto-ponto", is("dds dev=/dev/../etc/x -- /bin/x\n", SvcError::BadDev));
        check("dev-so-a-pasta", is("dds dev=/dev/ -- /bin/x\n", SvcError::BadDev) && is("dds dev=/dev -- /bin/x\n", SvcError::BadDev));
        check("dev-item-vazio", is("dds dev=/dev/a,,/dev/b -- /bin/x\n", SvcError::BadDev));
        check("dev-demais", is("dds dev=/dev/a,/dev/b,/dev/c,/dev/d,/dev/e -- /bin/x\n", SvcError::BadDev));
        check("dev-quatro", parse("dds dev=/dev/a,/dev/b,/dev/c,/dev/d -- /bin/x\n") == SvcError::Ok && T.s[0].ndev == 4);
        check("cap-chown-dac-fowner", parse("installd caps=chown,dac_override,fowner -- /bin/x\n") == SvcError::Ok &&
                                          T.s[0].caps == ((uint64_t(1) << CAP_CHOWN) | (uint64_t(1) << CAP_DAC_OVERRIDE) | (uint64_t(1) << CAP_FOWNER)));
        check("own-ok", parse("installd own=/data,/data/system/*,/apps/* -- /bin/x\n") == SvcError::Ok && T.s[0].nown == 3 &&
                            strcmp(T.s[0].own[0], "/data") == 0 && !T.s[0].own_tree[0] &&
                            strcmp(T.s[0].own[1], "/data/system") == 0 && T.s[0].own_tree[1] &&
                            strcmp(T.s[0].own[2], "/apps") == 0 && T.s[0].own_tree[2]);
        check("own-fora-de-data-e-apps", is("installd own=/etc -- /bin/x\n", SvcError::BadOwn) && is("installd own=/ -- /bin/x\n", SvcError::BadOwn) &&
                                             is("installd own=/datax -- /bin/x\n", SvcError::BadOwn) && is("installd own=/system/x -- /bin/x\n", SvcError::BadOwn));
        check("own-com-ponto-ponto", is("installd own=/data/../etc -- /bin/x\n", SvcError::BadOwn) && is("installd own=/data//x -- /bin/x\n", SvcError::BadOwn));
        check("own-barra-no-fim", is("installd own=/data/ -- /bin/x\n", SvcError::BadOwn));
        check("own-asterisco-so-no-fim", is("installd own=/data/*/x -- /bin/x\n", SvcError::BadOwn) && is("installd own=/data* -- /bin/x\n", SvcError::BadOwn));
        check("own-item-vazio-e-repetido", is("installd own=/data,,/apps -- /bin/x\n", SvcError::BadOwn) && is("installd own=/data,/data/* -- /bin/x\n", SvcError::BadOwn));
        check("own-demais", is("installd own=/data/a,/data/b,/data/c,/data/d,/data/e -- /bin/x\n", SvcError::BadOwn));
        check("own-opcao-repetida", is("installd own=/data own=/apps -- /bin/x\n", SvcError::BadOption));
        check("own-com-root", is("shell root own=/data -- /bin/sh\n", SvcError::BadOption));
        check("tty-fora-de-dev", is("shell root tty=/tmp/x -- /bin/sh\n", SvcError::BadTty));
        check("delegate-maiusculo", is("spawnd delegate=Fso -- /bin/x\n", SvcError::BadDelegate));
        check("delegate-com-barra", is("spawnd delegate=a/b -- /bin/x\n", SvcError::BadDelegate));
    }
    {  // numero da linha e limites
        size_t l = 0;
        check("linha-do-erro", parse("dds -- /bin/x\n# c\nappsd caps=zzz -- /bin/y\n", &l) == SvcError::BadCap && l == 3 && T.n == 0);
        check("erro-na-primeira-linha", parse("ruim\n", &l) != SvcError::Ok && l == 1);
        std::string many;
        UidTable big;
        std::string ubuf;
        for (int i = 0; i < 17; i++) {
            ubuf += "s" + std::to_string(i) + " " + std::to_string(1100 + i) + "\n";
            many += "s" + std::to_string(i) + " -- /bin/x\n";
        }
        check("tabela-grande-ok", uid_table_parse(ubuf.data(), ubuf.size(), &big, nullptr) == UidTabError::Ok);
        const std::string sixteen = many.substr(0, many.rfind("s16"));
        check("dezesseis-servicos", services_parse(sixteen.data(), sixteen.size(), big, &T, &l) == SvcError::Ok && T.n == 16);
        check("dezessete-servicos", services_parse(many.data(), many.size(), big, &T, &l) == SvcError::TooMany && T.n == 0 && l == 17);
        const std::string huge(kSvcFileMax + 1, '#');
        check("arquivo-grande-demais", services_parse(huge.data(), huge.size(), uids, &T, &l) == SvcError::TooBig);
        std::string edge;
        while (edge.size() + 64 <= kSvcFileMax) edge += std::string(62, '#') + "\n";
        edge.append(kSvcFileMax - edge.size(), '#');
        check("arquivo-no-limite", services_parse(edge.data(), edge.size(), uids, &T, &l) == SvcError::Ok);
        check("byte-nulo-na-linha", [&] {
            const char t[] = "dds -- /bin/x\0y\n";
            return services_parse(t, sizeof t - 1, uids, &T, &l) == SvcError::BadLine && T.n == 0;
        }());
    }
    {  // busca, arquivo e mensagens
        check("find", parse("dds -- /bin/x\nappsd -- /bin/y\n") == SvcError::Ok && services_find(T, "appsd") == &T.s[1] &&
                          services_find(T, "nada") == nullptr);
        char path[192];
        const char* tmp = getenv("TMPDIR");  // no Termux nao existe /tmp
        snprintf(path, sizeof path, "%s/fso-svc-%d", tmp && tmp[0] ? tmp : "/tmp", int(getpid()));
        FILE* f = fopen(path, "w");
        check("arquivo-temporario", f != nullptr);
        if (f) {
            fputs("spawnd caps=setuid -- /bin/x\n", f);
            fclose(f);
        }
        size_t l = 9;
        check("load-ok", services_load(path, uids, &T, &l) == SvcError::Ok && T.n == 1 && l == 0);
        unlink(path);
        check("load-inexistente", services_load(path, uids, &T, &l) == SvcError::Io && T.n == 0);
        bool all = true;
        for (int e = 0; e <= int(SvcError::TooManyArgs); e++) all = all && services_error_str(SvcError(e))[0] != '?';
        check("mensagens-de-erro", all);
    }

    {  // a tabela de emergencia tem que valer sem etc/uids
        UidTable none;
        memset(&none, 0, sizeof none);
        const char* t = services_fallback_text();
        check("fallback-valido", services_parse(t, strlen(t), none, &T, nullptr) == SvcError::Ok && T.n == 1 && T.s[0].root &&
                                     strcmp(T.s[0].argv[0], "/bin/sh") == 0 && strcmp(T.s[0].tty, "/dev/ttyAMA0") == 0);
    }
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
