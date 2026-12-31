// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
struct Log : SvLog {
    std::vector<std::string> lines;
    void line(const char* m) override { lines.push_back(m); }
};
static std::string tmpdir() {
    const char* t = getenv("TMPDIR");
    return std::string(t && t[0] ? t : "/tmp") + "/fso-tables-" + std::to_string(int(getpid()));
}
static void put(const std::string& path, const std::string& text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) { printf("FALHOU escrever %s\n", path.c_str()); exit(1); }
    fputs(text.c_str(), f);
    fclose(f);
}

int main() {
    const std::string dir = tmpdir();
    if (system(("mkdir -p " + dir).c_str()) != 0) return 1;
    const std::string u = dir + "/uids", s = dir + "/services";
    ServiceTable t;
    {
        put(u, "dds 1000\nspawnd 1010\n");
        put(s, "dds -- /system/dds/dds\nspawnd caps=setuid,setgid delegate=fso -- /system/spawnd/spawnd\n");
        Log l;
        check("ok-do-arquivo", tables_load(u.c_str(), s.c_str(), &t, l) && t.n == 2 && l.lines.empty());
    }
    {
        put(s, "dds -- /bin/x\nspawnd caps=zzz -- /bin/y\n");
        Log l;
        check("services-ruim-cai-na-emergencia", !tables_load(u.c_str(), s.c_str(), &t, l) && t.n == 1 && t.s[0].root && strcmp(t.s[0].name, "shell") == 0);
        check("services-ruim-diz-a-linha", l.lines.size() == 1 && l.lines[0].find("linha 2") != std::string::npos && l.lines[0].find("emergencia") != std::string::npos);
    }
    {
        put(u, "dds 1000\ndds 1001\n");
        put(s, "dds -- /bin/x\n");
        Log l;
        check("uids-ruim-cai-na-emergencia", !tables_load(u.c_str(), s.c_str(), &t, l) && t.n == 1 && t.s[0].root);
        check("uids-ruim-diz-a-linha", l.lines.size() == 1 && l.lines[0].find("linha 2") != std::string::npos);
    }
    {
        Log l;
        check("sem-uids-cai-na-emergencia", !tables_load((dir + "/nao-existe").c_str(), s.c_str(), &t, l) && t.n == 1);
        put(u, "dds 1000\n");
        Log l2;
        check("sem-services-cai-na-emergencia", !tables_load(u.c_str(), (dir + "/nao-existe").c_str(), &t, l2) && t.n == 1 && l2.lines.size() == 1);
    }
    {  // services valido mas sem nome em uids: erro vira emergencia, nao crash
        put(u, "dds 1000\n");
        put(s, "spawnd -- /bin/x\n");
        Log l;
        check("nome-fora-de-uids", !tables_load(u.c_str(), s.c_str(), &t, l) && t.n == 1 && l.lines[0].find("linha 1") != std::string::npos);
    }
    {  // os arquivos de verdade do repositorio (o teste roda em system/init)
        Log l;
        const bool ok = tables_load("../../etc/uids", "../../etc/services", &t, l);
        check("etc-do-repositorio-carrega", ok && l.lines.empty());
        const ServiceSpec* dds = services_find(t, "dds");
        const ServiceSpec* ip = services_find(t, "inputd");
        const ServiceSpec* ap = services_find(t, "appsd");
        const ServiceSpec* sp = services_find(t, "spawnd");
        const ServiceSpec* sh = services_find(t, "shell");
        const ServiceSpec* in = services_find(t, "installd");
        check("etc-oito-servicos", t.n == 8 && services_find(t, "teclado") && services_find(t, "systemui") && dds && ip && ap && sp && sh && in);
        if (in) {
            check("etc-installd", in->uid == 1003 && !in->root && in->argc == 4 && strcmp(in->argv[0], "/system/installd/installd") == 0 &&
                                      strcmp(in->argv[1], "/") == 0 && strcmp(in->argv[2], "/dev/socket/installd") == 0 && strcmp(in->argv[3], "1004") == 0 &&
                                      in->caps == ((uint64_t(1) << 6) | (uint64_t(1) << 7) | (uint64_t(1) << 0) | (uint64_t(1) << 1) | (uint64_t(1) << 3)) &&
                                      in->nown == 3 && strcmp(in->own[0], "/data") == 0 && strcmp(in->own[1], "/data/system") == 0 && strcmp(in->own[2], "/data/apps") == 0 &&
                                      !in->own_tree[0] && in->own_tree[1] && in->own_tree[2]);
        }
        if (dds && ip && ap && sp && sh) {
            check("etc-dds", dds->uid == 1000 && !dds->root && dds->ndev == 2 && strcmp(dds->dev[0], "/dev/fb0") == 0 && strcmp(dds->dev[1], "/dev/dri/card0") == 0 && strcmp(dds->argv[0], "/system/dds/dds") == 0 &&
                                   dds->argc == 5 && strcmp(dds->argv[1], "/dev/dri/card0,/dev/fb0") == 0 && strcmp(dds->argv[2], "/dev/socket/dds") == 0 &&
                                   strcmp(dds->argv[3], "/dev/socket/dds-ctl") == 0 && strcmp(dds->argv[4], "/dev/socket/dds-input") == 0);
            check("etc-inputd", ip && ip->uid == 1001 && !ip->root && ip->caps == 0 && ip->ndev == 4 && strcmp(ip->dev[0], "/dev/input/event0") == 0 &&
                                    strcmp(ip->dev[3], "/dev/input/event3") == 0 && strcmp(ip->argv[0], "/system/inputd/inputd") == 0 && ip->argc == 3 &&
                                    strcmp(ip->argv[1], "/dev/input") == 0 && strcmp(ip->argv[2], "/dev/socket/dds-input") == 0);
            check("etc-appsd", ap->uid == 1002 && !ap->root && ap->caps == 0 && ap->argc == 5 && strcmp(ap->argv[4], "/dev/socket/dds-ctl") == 0);
            check("etc-spawnd", sp->uid == 1010 && sp->caps == ((uint64_t(1) << 6) | (uint64_t(1) << 7)) && sp->nofile == 32768 &&
                                    strcmp(sp->delegate, "fso") == 0 && sp->argc == 4 && strcmp(sp->argv[2], "/sys/fs/cgroup/fso") == 0 &&
                                    strcmp(sp->argv[3], "/dev/socket/spawnd") == 0);
            check("etc-shell", sh->root && strcmp(sh->tty, "/dev/ttyAMA0") == 0 && strcmp(sh->argv[0], "/bin/sh") == 0);
            check("etc-shell-por-ultimo", &t.s[7] == sh);
        }
    }
    if (system(("rm -rf " + dir).c_str()) != 0) {}
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
