// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "cgtree.h"

#include <errno.h>
#include <map>
#include <stdio.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

// Um "kernel" de mentira: mkdir cria os arquivos padrao do cgroup; write so em arquivo que existe.
class FakeFs : public InitFs {
public:
    std::map<std::string, std::string> files;
    std::map<std::string, bool> dirs;
    std::map<std::string, std::pair<uint32_t, uint32_t>> owner;
    std::vector<std::string> log;
    std::string fail_on;  // operacao+caminho que falha, ex.: "mkdir /x"
    int fail_err = EIO;

    explicit FakeFs(const char* controllers = "cpuset cpu io memory hugetlb pids rdma") {
        files["/cg/cgroup.controllers"] = controllers;
        files["/cg/cgroup.subtree_control"] = "";
        files["/cg/cgroup.procs"] = "";
        dirs["/cg"] = true;
    }
    bool failing(const std::string& op, const char* path) { return fail_on == op + " " + path; }
    int read_file(const char* path, char* buf, size_t cap, size_t* n) override {
        log.push_back(std::string("read ") + path);
        if (failing("read", path)) return fail_err;
        auto it = files.find(path);
        if (it == files.end()) return ENOENT;
        snprintf(buf, cap, "%s", it->second.c_str());
        *n = strlen(buf);
        return 0;
    }
    int write_file(const char* path, const char* text) override {
        log.push_back(std::string("write ") + path + " " + text);
        if (failing("write", path)) return fail_err;
        auto it = files.find(path);
        if (it == files.end()) return ENOENT;
        it->second = text;
        return 0;
    }
    int make_dir(const char* path, mode_t) override {
        log.push_back(std::string("mkdir ") + path);
        if (failing("mkdir", path)) return fail_err;
        if (dirs.count(path)) return EEXIST;
        dirs[path] = true;
        for (const char* f : {"cgroup.procs", "cgroup.subtree_control", "cgroup.threads", "memory.max"})
            files[std::string(path) + "/" + f] = "";
        return 0;
    }
    int change_owner(const char* path, uid_t u, gid_t g) override {
        log.push_back(std::string("chown ") + path);
        if (failing("chown", path)) return fail_err;
        if (!files.count(path) && !dirs.count(path)) return ENOENT;
        owner[path] = {u, g};
        return 0;
    }
    int change_owner_tree(const char*, uid_t, gid_t) override { return ENOSYS; }
    size_t index_of(const std::string& prefix) const {
        for (size_t i = 0; i < log.size(); i++)
            if (log[i].compare(0, prefix.size(), prefix) == 0) return i;
        return log.size();
    }
};

static CgTreeResult run(FakeFs& fs) { return cgtree_prepare(fs, "/cg", "fso", "spawnd", 1010, 1010); }

int main() {
    {
        FakeFs fs;
        const CgTreeResult r = run(fs);
        check("ok", r.code == CgTreeError::Ok && r.err == 0);
        check("liga-na-raiz", fs.files["/cg/cgroup.subtree_control"] == "+memory +cpu +pids");
        check("liga-na-base", fs.files["/cg/fso/cgroup.subtree_control"] == "+memory +cpu +pids");
        check("cria-base-e-folha", fs.dirs.count("/cg/fso") && fs.dirs.count("/cg/fso/spawnd"));
        check("dono-da-pasta-base", fs.owner["/cg/fso"] == std::make_pair(1010u, 1010u));
        check("dono-dos-tres-arquivos", fs.owner["/cg/fso/cgroup.procs"].first == 1010 && fs.owner["/cg/fso/cgroup.subtree_control"].first == 1010 &&
                                            fs.owner["/cg/fso/cgroup.threads"].second == 1010);
        check("nao-entrega-limites-nem-raiz", !fs.owner.count("/cg/fso/memory.max") && !fs.owner.count("/cg") && !fs.owner.count("/cg/cgroup.procs"));
        check("folha-fica-de-root", !fs.owner.count("/cg/fso/spawnd"));
        check("ordem-raiz-antes-da-base-antes-da-folha",
              fs.index_of("write /cg/cgroup.subtree_control") < fs.index_of("mkdir /cg/fso") &&
                  fs.index_of("mkdir /cg/fso") < fs.index_of("write /cg/fso/cgroup.subtree_control") &&
                  fs.index_of("write /cg/fso/cgroup.subtree_control") < fs.index_of("mkdir /cg/fso/spawnd") &&
                  fs.index_of("mkdir /cg/fso/spawnd") < fs.index_of("chown /cg/fso"));
        // o chown da base so depois de ligar os controladores nela: o dono nao pode ligar antes
        const size_t before = fs.log.size();
        const CgTreeResult again = run(fs);
        check("repetir-e-ok", again.code == CgTreeError::Ok && fs.log.size() > before);
        check("repetir-nao-mexe-nos-donos", fs.owner["/cg/fso"].first == 1010);
    }
    {
        FakeFs fs("cpu memory");
        const CgTreeResult r = run(fs);
        check("falta-pids", r.code == CgTreeError::Missing && strcmp(r.what, "pids") == 0);
        check("falta-nada-escrito", fs.log.size() == 1);
    }
    {
        FakeFs fs("cpuset memorycpu pids");  // "memorycpu" nao e "memory" nem "cpu"
        check("palavra-inteira", run(fs).code == CgTreeError::Missing);
    }
    {
        FakeFs fs;
        fs.files.erase("/cg/cgroup.controllers");
        const CgTreeResult r = run(fs);
        check("sem-controllers", r.code == CgTreeError::Controllers && r.err == ENOENT);
    }
    struct Case { const char* name; const char* fail; CgTreeError want; };
    const Case cases[] = {
        {"falha-liga-raiz", "write /cg/cgroup.subtree_control", CgTreeError::EnableRoot},
        {"falha-mkdir-base", "mkdir /cg/fso", CgTreeError::MakeBase},
        {"falha-liga-base", "write /cg/fso/cgroup.subtree_control", CgTreeError::EnableBase},
        {"falha-mkdir-folha", "mkdir /cg/fso/spawnd", CgTreeError::MakeLeaf},
        {"falha-chown-pasta", "chown /cg/fso", CgTreeError::Chown},
        {"falha-chown-procs", "chown /cg/fso/cgroup.procs", CgTreeError::Chown},
        {"falha-chown-subtree", "chown /cg/fso/cgroup.subtree_control", CgTreeError::Chown},
        {"falha-chown-threads", "chown /cg/fso/cgroup.threads", CgTreeError::Chown},
    };
    for (const Case& c : cases) {
        FakeFs fs;
        fs.fail_on = c.fail;
        fs.fail_err = EACCES;
        const CgTreeResult r = run(fs);
        check(c.name, r.code == c.want && r.err == EACCES && strstr(c.fail, r.what) != nullptr);
    }
    {
        FakeFs fs;
        fs.fail_on = "chown /cg/fso/cgroup.threads";
        fs.fail_err = ENOENT;
        check("threads-ausente-e-tolerado", run(fs).code == CgTreeError::Ok);
        FakeFs fs2;
        fs2.fail_on = "chown /cg/fso/cgroup.procs";
        fs2.fail_err = ENOENT;
        check("procs-ausente-nao-e-tolerado", run(fs2).code == CgTreeError::Chown);
    }
    {
        FakeFs fs;
        fs.fail_on = "mkdir /cg/fso";
        fs.fail_err = EEXIST;
        FakeFs pre;
        pre.dirs["/cg/fso"] = true;
        for (const char* f : {"cgroup.procs", "cgroup.subtree_control", "cgroup.threads"}) pre.files[std::string("/cg/fso/") + f] = "";
        check("base-ja-existe", run(pre).code == CgTreeError::Ok);
    }
    {  // caminhos fora das regras: nada e tocado
        const char* bad_root[] = {nullptr, "", "/", "cg", "/cg/", "/cg//x", "/cg/./x", "/cg/../x", "/cg x", "/cg\x01"};
        bool all = true;
        for (const char* rt : bad_root) {
            FakeFs fs;
            const CgTreeResult r = cgtree_prepare(fs, rt, "fso", "spawnd", 1, 1);
            all = all && r.code == CgTreeError::BadPath && fs.log.empty();
        }
        check("cgroot-ruim", all);
        const char* bad_name[] = {nullptr, "", "Fso", "1fso", "a/b", "..", "a.b", "a b", "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"};
        all = true;
        for (const char* nm : bad_name) {
            FakeFs fs;
            const CgTreeResult a = cgtree_prepare(fs, "/cg", nm, "spawnd", 1, 1);
            const CgTreeResult b = cgtree_prepare(fs, "/cg", "fso", nm, 1, 1);
            all = all && a.code == CgTreeError::BadPath && b.code == CgTreeError::BadPath && fs.log.empty();
        }
        check("nome-ruim", all);
        bool msgs = true;
        for (int e = 0; e <= int(CgTreeError::Chown); e++) msgs = msgs && cgtree_error_str(CgTreeError(e))[0] != '?';
        check("mensagens-de-erro", msgs);
    }
    {  // de verdade: so com root e um cgroup v2 que possamos mexer; senao pulado
        const char* root = "/sys/fs/cgroup";
        struct stat st;
        char test_dir[128];
        snprintf(test_dir, sizeof test_dir, "%s/fso-test-%d", root, int(getpid()));
        char ctl[160];
        snprintf(ctl, sizeof ctl, "%s/cgroup.controllers", root);
        if (geteuid() != 0 || stat(ctl, &st) != 0) {
            printf("pulado cgtree-real (precisa de root e cgroup v2 em %s)\n", root);
        } else {
            // cria uma arvore de teste dentro de um cgroup proprio, sem mexer na raiz do sistema
            RealInitFs fs;
            if (mkdir(test_dir, 0755) != 0) {
                printf("pulado cgtree-real (nao consegui criar %s)\n", test_dir);
            } else {
                char cg_ctl[192];
                snprintf(cg_ctl, sizeof cg_ctl, "%s/cgroup.controllers", test_dir);
                char buf[256];
                size_t n = 0;
                const bool has = fs.read_file(cg_ctl, buf, sizeof buf, &n) == 0 && strstr(buf, "memory") && strstr(buf, "pids");
                if (!has) {
                    printf("pulado cgtree-real (controladores indisponiveis)\n");
                } else {
                    const CgTreeResult r = cgtree_prepare(fs, test_dir, "fso", "spawnd", 1010, 1010);
                    check("real-ok", r.code == CgTreeError::Ok);
                    char p[256];
                    snprintf(p, sizeof p, "%s/fso/cgroup.procs", test_dir);
                    check("real-dono", stat(p, &st) == 0 && st.st_uid == 1010 && st.st_gid == 1010);
                    snprintf(p, sizeof p, "%s/fso/spawnd", test_dir);
                    check("real-folha", stat(p, &st) == 0 && st.st_uid == 0);
                    snprintf(p, sizeof p, "%s/fso/spawnd", test_dir);
                    rmdir(p);
                    snprintf(p, sizeof p, "%s/fso", test_dir);
                    rmdir(p);
                }
                rmdir(test_dir);
            }
        }
    }

    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
