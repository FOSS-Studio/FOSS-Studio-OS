// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "prepare.h"

#include "cgtree.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

int prepare_services(InitFs& fs, const ServiceTable& table, ServiceRunner& runner, const char* cgroot, SvLog& log) {
    int failed = 0;
    char m[512];
    struct Done {
        char base[kSvcNameMax + 1];
        uint32_t uid;
    } done[kSvcMax];
    size_t ndone = 0;

    for (size_t i = 0; i < table.n; i++) {
        const ServiceSpec& s = table.s[i];
        if (!runner.exists(s.argv[0])) continue;
        if (!s.root) {  // root ja pode abrir qualquer dispositivo
            for (uint32_t d = 0; d < s.ndev; d++) {
                const int e = fs.change_owner(s.dev[d], s.uid, s.gid);
                if (e != 0) {
                    snprintf(m, sizeof m, "init: %s: dono de %s: %s", s.name, s.dev[d], strerror(e));
                    log.line(m);
                    failed++;
                }
            }
        }
        if (!s.root) {
            for (uint32_t o = 0; o < s.nown; o++) {
                int e = fs.make_dir(s.own[o], 0755);
                if (e == EEXIST) e = 0;
                if (e == 0) e = s.own_tree[o] ? fs.change_owner_tree(s.own[o], s.uid, s.gid) : fs.change_owner(s.own[o], s.uid, s.gid);
                if (e != 0) {
                    snprintf(m, sizeof m, "init: %s: dono de %s: %s", s.name, s.own[o], strerror(e));
                    log.line(m);
                    failed++;
                }
            }
        }
        if (!s.delegate[0]) continue;
        bool conflict = false, known = false;
        for (size_t k = 0; k < ndone; k++) {
            if (strcmp(done[k].base, s.delegate) != 0) continue;
            if (done[k].uid != s.uid) conflict = true;
            else known = true;
        }
        if (conflict) {  // a pasta ja foi entregue a outro uid: nao tomar de volta
            snprintf(m, sizeof m, "init: %s: delegate=%s ja pertence a outro servico", s.name, s.delegate);
            log.line(m);
            failed++;
            continue;
        }
        const CgTreeResult r = cgtree_prepare(fs, cgroot, s.delegate, s.name, s.uid, s.gid);
        if (r.code != CgTreeError::Ok) {
            snprintf(m, sizeof m, "init: %s: cgroup: %s (%.200s): %s", s.name, cgtree_error_str(r.code), r.what, strerror(r.err));
            log.line(m);
            failed++;
            continue;
        }
        if (!known) {  // mesma pasta, mesmo dono, outro servico: so ganha a sua folha
            snprintf(done[ndone].base, sizeof done[ndone].base, "%s", s.delegate);
            done[ndone++].uid = s.uid;
        }
        snprintf(m, sizeof m, "init: %s: cgroup %s/%s pronto", s.name, s.delegate, s.name);
        log.line(m);
    }
    return failed;
}
