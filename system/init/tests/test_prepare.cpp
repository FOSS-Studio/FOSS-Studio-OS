// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "prepare.h"

#include <errno.h>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

class FakeFs : public InitFs {
public:
    std::map<std::string, std::string> files;
    std::map<std::string, bool> dirs;
    std::map<std::string, std::pair<uint32_t, uint32_t>> owner;
    std::string fail_on;
    FakeFs() {
        files["/cg/cgroup.controllers"] = "cpu memory pids";
        files["/cg/cgroup.subtree_control"] = "";
        dirs["/cg"] = true;
        for (const char* d : {"/dev/fb0", "/dev/input0"}) files[d] = "";
    }
    int read_file(const char* p, char* b, size_t cap, size_t* n) override {
        auto it = files.find(p);
        if (it == files.end()) return ENOENT;
        snprintf(b, cap, "%s", it->second.c_str());
        *n = strlen(b);
        return 0;
    }
    int write_file(const char* p, const char* t) override {
        auto it = files.find(p);
        if (it == files.end()) return ENOENT;
        it->second = t;
        return 0;
    }
    int make_dir(const char* p, mode_t) override {
        if (dirs.count(p)) return EEXIST;
        dirs[p] = true;
        for (const char* f : {"cgroup.procs", "cgroup.subtree_control", "cgroup.threads"}) files[std::string(p) + "/" + f] = "";
        return 0;
    }
    int change_owner(const char* p, uid_t u, gid_t g) override {
        if (fail_on == p) return EACCES;
        if (!files.count(p) && !dirs.count(p)) return ENOENT;
        owner[p] = {u, g};
        return 0;
    }
    std::vector<std::string> tree_calls;
    int change_owner_tree(const char* p, uid_t u, gid_t g) override {
        tree_calls.push_back(p);
        if (fail_on == p) return EACCES;
        if (!dirs.count(p)) return ENOENT;
        owner[p] = {u, g};
        return 0;
    }
};
struct Runner : ServiceRunner {
    std::vector<std::string> missing;
    bool exists(const char* exe) override {
        for (auto& m : missing)
            if (m == exe) return false;
        return true;
    }
    StartResult start(const ServiceSpec&) override { return StartResult{true, 2, StartStep::None, 0}; }
};
struct Log : SvLog {
    std::vector<std::string> lines;
    void line(const char* m) override { lines.push_back(m); }
    bool has(const char* part) const {
        for (auto& l : lines)
            if (l.find(part) != std::string::npos) return true;
        return false;
    }
};

static ServiceSpec spec(const char* name, uint32_t uid, bool root = false) {
    ServiceSpec s;
    memset(&s, 0, sizeof s);
    snprintf(s.name, sizeof s.name, "%s", name);
    snprintf(s.argv[0], sizeof s.argv[0], "/bin/%s", name);
    s.argc = 1;
    s.uid = s.gid = uid;
    s.root = root;
    return s;
}

int main() {
    {  // dds com dev, spawnd com delegate, shell root
        FakeFs fs;
        Runner r;
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec dds = spec("dds", 1000);
        snprintf(dds.dev[0], sizeof dds.dev[0], "/dev/fb0");
        snprintf(dds.dev[1], sizeof dds.dev[1], "/dev/input0");
        dds.ndev = 2;
        ServiceSpec sp = spec("spawnd", 1010);
        snprintf(sp.delegate, sizeof sp.delegate, "fso");
        ServiceSpec sh = spec("shell", 0, true);
        snprintf(sh.dev[0], sizeof sh.dev[0], "/dev/fb0");
        sh.ndev = 1;
        t.s[t.n++] = dds;
        t.s[t.n++] = sp;
        t.s[t.n++] = sh;
        const int failed = prepare_services(fs, t, r, "/cg", l);
        check("sem-falhas", failed == 0);
        check("dev-entregue", fs.owner["/dev/fb0"] == std::make_pair(1000u, 1000u) && fs.owner["/dev/input0"].first == 1000);
        check("root-nao-mexe-em-dev", fs.owner["/dev/fb0"].first != 0);
        check("cgroup-pronto", fs.dirs.count("/cg/fso/spawnd") && fs.owner["/cg/fso"].first == 1010 && l.has("spawnd: cgroup fso/spawnd pronto"));
    }
    {  // own=: cria se faltar, passa o dono; "/*" percorre a arvore; falha conta e o resto segue
        FakeFs fs;
        fs.dirs["/data"] = true;
        Runner r;
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec in = spec("installd", 1003);
        snprintf(in.own[0], sizeof in.own[0], "/data");
        in.own_tree[0] = false;
        snprintf(in.own[1], sizeof in.own[1], "/data/system");
        in.own_tree[1] = true;
        snprintf(in.own[2], sizeof in.own[2], "/apps");
        in.own_tree[2] = true;
        in.nown = 3;
        t.s[t.n++] = in;
        check("own-sem-falhas", prepare_services(fs, t, r, "/cg", l) == 0);
        check("own-pasta-existente-so-muda-o-dono", fs.owner["/data"] == std::make_pair(1003u, 1003u) && fs.tree_calls.size() == 2);
        check("own-cria-o-que-falta", fs.dirs.count("/data/system") && fs.dirs.count("/apps"));
        check("own-arvore-so-com-barra-asterisco", fs.tree_calls[0] == "/data/system" && fs.tree_calls[1] == "/apps" &&
                                                    fs.owner["/data/system"].first == 1003 && fs.owner["/apps"].first == 1003);
    }
    {
        FakeFs fs;
        fs.fail_on = "/data";
        Runner r;
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec in = spec("installd", 1003);
        snprintf(in.own[0], sizeof in.own[0], "/data");
        snprintf(in.own[1], sizeof in.own[1], "/apps");
        in.own_tree[1] = true;
        in.nown = 2;
        t.s[t.n++] = in;
        check("own-falha-conta-e-segue", prepare_services(fs, t, r, "/cg", l) == 1 && l.has("installd: dono de /data") && fs.owner["/apps"].first == 1003);
    }
    {  // executavel ausente: nao mexe nas pastas
        FakeFs fs;
        Runner r;
        r.missing = {"/bin/installd"};
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec in = spec("installd", 1003);
        snprintf(in.own[0], sizeof in.own[0], "/apps");
        in.nown = 1;
        t.s[t.n++] = in;
        check("own-executavel-ausente", prepare_services(fs, t, r, "/cg", l) == 0 && !fs.dirs.count("/apps") && fs.owner.empty());
    }
    {  // executavel ausente: nada e preparado para ele
        FakeFs fs;
        Runner r;
        r.missing = {"/bin/spawnd", "/bin/dds"};
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec dds = spec("dds", 1000);
        snprintf(dds.dev[0], sizeof dds.dev[0], "/dev/fb0");
        dds.ndev = 1;
        ServiceSpec sp = spec("spawnd", 1010);
        snprintf(sp.delegate, sizeof sp.delegate, "fso");
        t.s[t.n++] = dds;
        t.s[t.n++] = sp;
        check("ausente-sem-falha", prepare_services(fs, t, r, "/cg", l) == 0);
        check("ausente-nada-feito", fs.owner.empty() && !fs.dirs.count("/cg/fso") && l.lines.empty());
    }
    {  // falhas contam e o resto continua
        FakeFs fs;
        fs.fail_on = "/dev/fb0";
        Runner r;
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec dds = spec("dds", 1000);
        snprintf(dds.dev[0], sizeof dds.dev[0], "/dev/fb0");
        snprintf(dds.dev[1], sizeof dds.dev[1], "/dev/input0");
        dds.ndev = 2;
        ServiceSpec sp = spec("spawnd", 1010);
        snprintf(sp.delegate, sizeof sp.delegate, "fso");
        t.s[t.n++] = dds;
        t.s[t.n++] = sp;
        check("dev-falha-conta", prepare_services(fs, t, r, "/cg", l) == 1);
        check("dev-falha-no-log", l.has("dds: dono de /dev/fb0: Permission denied"));
        check("dev-falha-continua", fs.owner["/dev/input0"].first == 1000 && fs.dirs.count("/cg/fso/spawnd"));
    }
    {  // cgroup falha (controlador ausente)
        FakeFs fs;
        fs.files["/cg/cgroup.controllers"] = "cpu";
        Runner r;
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec sp = spec("spawnd", 1010);
        snprintf(sp.delegate, sizeof sp.delegate, "fso");
        t.s[t.n++] = sp;
        check("cgroup-falha-conta", prepare_services(fs, t, r, "/cg", l) == 1);
        check("cgroup-falha-no-log", l.has("spawnd: cgroup:") && l.has("memory"));
    }
    {  // dois servicos na mesma pasta: mesmo dono ganha a folha; outro dono e recusado
        FakeFs fs;
        Runner r;
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        ServiceSpec a = spec("spawnd", 1010), b = spec("outro", 1010), c = spec("intruso", 1011);
        for (ServiceSpec* s : {&a, &b, &c}) snprintf(s->delegate, sizeof s->delegate, "fso");
        t.s[t.n++] = a;
        t.s[t.n++] = b;
        t.s[t.n++] = c;
        check("conflito-conta-um", prepare_services(fs, t, r, "/cg", l) == 1);
        check("mesmo-dono-ganha-folha", fs.dirs.count("/cg/fso/spawnd") && fs.dirs.count("/cg/fso/outro"));
        check("outro-dono-recusado", !fs.dirs.count("/cg/fso/intruso") && fs.owner["/cg/fso"].first == 1010 && l.has("intruso: delegate=fso ja pertence"));
    }
    {
        FakeFs fs;
        Runner r;
        Log l;
        ServiceTable t;
        memset(&t, 0, sizeof t);
        check("tabela-vazia", prepare_services(fs, t, r, "/cg", l) == 0 && l.lines.empty());
    }
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
