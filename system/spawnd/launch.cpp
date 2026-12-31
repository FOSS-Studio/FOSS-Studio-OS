// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "launch.h"

#include <string.h>

namespace {

bool lower(char c) { return c >= 'a' && c <= 'z'; }
bool digit(char c) { return c >= '0' && c <= '9'; }

// caminho em componentes separados por '/': nenhum vazio, nenhum "." ou "..". Um
// componente vazio cobre barra no comeco, no fim e barra dupla.
bool components_ok(const char* p, size_t from, size_t len) {
    size_t start = from;
    for (size_t i = from; i <= len; i++) {
        if (i == len || p[i] == '/') {
            const size_t n = i - start;
            if (n == 0) return false;
            if (n == 1 && p[start] == '.') return false;
            if (n == 2 && p[start] == '.' && p[start + 1] == '.') return false;
            start = i + 1;
        }
    }
    return true;
}

bool path_char(char c) { return lower(c) || digit(c) || c == '.' || c == '-' || c == '_' || c == '/'; }

// monta uma string num buffer sem estourar
struct Buf {
    char* p;
    size_t cap;
    size_t len;
    bool ok;
    Buf(char* b, size_t c) : p(b), cap(c), len(0), ok(true) { p[0] = 0; }
    void add(const char* s) {
        const size_t n = strlen(s);
        if (len + n + 1 > cap) { ok = false; return; }
        memcpy(p + len, s, n + 1);
        len += n;
    }
    void add_uint(uint32_t v) {
        char t[12];
        size_t i = sizeof t;
        t[--i] = 0;
        do { t[--i] = char('0' + v % 10); v /= 10; } while (v);
        add(t + i);
    }
};

// "/" vale como prefixo vazio
const char* prefix_of(const char* base) { return base[0] == '/' && base[1] == 0 ? "" : base; }

}  // namespace

bool launch_valid_base(const char* p) {
    if (!p || p[0] != '/') return false;
    const size_t n = strlen(p);
    if (n > kLaunchRootMax) return false;
    if (n == 1) return true;
    for (size_t i = 0; i < n; i++)
        if (!path_char(p[i]) && !(p[i] >= 'A' && p[i] <= 'Z')) return false;
    return components_ok(p, 1, n);
}

bool launch_valid_id(const char* id) {
    if (!id) return false;
    const size_t n = strlen(id);
    if (n < 3 || n > kLaunchIdMax) return false;
    size_t parts = 0;
    bool part_start = true;
    for (size_t i = 0; i < n; i++) {
        const char c = id[i];
        if (c == '.') {
            if (part_start) return false;  // parte vazia
            part_start = true;
            continue;
        }
        if (part_start) {
            if (!lower(c)) return false;  // cada parte comeca com letra minuscula
            parts++;
            part_start = false;
        } else if (!(lower(c) || digit(c) || c == '_')) {
            return false;
        }
    }
    return !part_start && parts >= 2;  // nao termina em '.'
}

bool launch_valid_executable(const char* p) {
    if (!p) return false;
    const size_t n = strlen(p);
    if (n == 0 || n > kLaunchExecMax) return false;
    for (size_t i = 0; i < n; i++)
        if (!path_char(p[i])) return false;
    return components_ok(p, 0, n);
}

LaunchError launch_plan(const LaunchIn& in, LaunchPlan* out) {
    memset(out, 0, sizeof *out);
    if (!launch_valid_base(in.root)) return LaunchError::BadRoot;
    if (!launch_valid_base(in.cgroup_base)) return LaunchError::BadCgroupBase;
    if (!launch_valid_id(in.id)) return LaunchError::BadId;
    if (in.uid < 10000 || in.uid > 19999) return LaunchError::BadUid;
    if (!launch_valid_executable(in.executable)) return LaunchError::BadExecutable;
    LaunchPlan p;
    memset(&p, 0, sizeof p);
    if (!app_limits(in.mem_total, kSpForeground, &p.limits)) return LaunchError::BadMemTotal;

    const char* root = prefix_of(in.root);
    Buf app(p.app_dir, sizeof p.app_dir);
    app.add(root); app.add(in.system ? "/system/apps/" : "/apps/"); app.add(in.id);
    Buf ex(p.exec_path, sizeof p.exec_path);
    ex.add(p.app_dir); ex.add("/current/"); ex.add(in.executable);
    Buf home(p.home, sizeof p.home);
    home.add(root); home.add("/data/"); home.add(in.id);
    Buf env(p.env_home, sizeof p.env_home);
    env.add("HOME="); env.add(p.home);
    Buf cg(p.cgroup, sizeof p.cgroup);
    cg.add(prefix_of(in.cgroup_base)); cg.add("/app-"); cg.add_uint(in.uid);
    // nunca acontece com as medidas acima; se acontecer, recusa em vez de truncar
    if (!app.ok || !ex.ok || !home.ok || !env.ok || !cg.ok) return LaunchError::BadRoot;
    p.uid = in.uid;
    p.gid = in.uid;
    *out = p;
    return LaunchError::Ok;
}
