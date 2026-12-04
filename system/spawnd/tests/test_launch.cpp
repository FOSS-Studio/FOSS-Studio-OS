// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Plano de lancamento de um app (launch.h).
// O libc++ do Termux usa CHAR_BIT em <string> sem declara-lo; byte tem 8 bits aqui.
#include <limits.h>
#ifndef CHAR_BIT
#define CHAR_BIT 8
#endif

#include "launch.h"

#include <stdio.h>
#include <string.h>
#include <string>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x9E3779B97F4A7C15ull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static const uint64_t MiB = uint64_t(1) << 20;

static LaunchIn in(const char* root, const char* id, uint32_t uid, const char* exe) {
    LaunchIn i;
    i.root = root;
    i.cgroup_base = "/sys/fs/cgroup/fso";
    i.id = id;
    i.uid = uid;
    i.executable = exe;
    i.mem_total = 8192 * MiB;
    return i;
}
static bool zero(const LaunchPlan& p) {
    static const LaunchPlan z = {};
    return memcmp(&p, &z, sizeof p) == 0;
}
static std::string repeat(char c, size_t n) { return std::string(n, c); }

int main() {
    LaunchPlan p;

    // montagem
    check("monta-no-root-barra", launch_plan(in("/", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::Ok &&
                                     !strcmp(p.exec_path, "/apps/br.exemplo.app/current/bin/calc") && !strcmp(p.app_dir, "/apps/br.exemplo.app") &&
                                     !strcmp(p.home, "/data/br.exemplo.app") && !strcmp(p.env_home, "HOME=/data/br.exemplo.app"));
    check("monta-com-root-comum", launch_plan(in("/data/fso", "br.exemplo.app", 10042, "bin/calc"), &p) == LaunchError::Ok &&
                                      !strcmp(p.exec_path, "/data/fso/apps/br.exemplo.app/current/bin/calc") &&
                                      !strcmp(p.home, "/data/fso/data/br.exemplo.app") && !strcmp(p.env_home, "HOME=/data/fso/data/br.exemplo.app"));
    check("cgroup-pelo-uid", !strcmp(p.cgroup, "/sys/fs/cgroup/fso/app-10042"));
    check("uid-e-gid-iguais", p.uid == 10042 && p.gid == 10042);
    check("limites-de-primeiro-plano", p.limits.mem_max == 5120 * MiB && p.limits.mem_high == 4608 * MiB && p.limits.cpu_weight == 100 &&
                                           p.limits.pids_max == 4096 && p.limits.nofile == 32768);
    {
        LaunchIn i = in("/x", "br.exemplo.app", 19999, "calc");
        i.cgroup_base = "/";
        check("cgroup-base-barra", launch_plan(i, &p) == LaunchError::Ok && !strcmp(p.cgroup, "/app-19999") && !strcmp(p.exec_path, "/x/apps/br.exemplo.app/current/calc"));
    }
    check("raiz-do-termux", launch_plan(in("/data/data/com.termux/files/home/os-audit/os", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::Ok);

    // o codigo e os dados ficam em pastas diferentes e nenhuma contem a outra
    {
        launch_plan(in("/", "br.exemplo.app", 10000, "bin/calc"), &p);
        const std::string a = p.app_dir, h = p.home;
        check("codigo-e-dados-separados", a != h && h.compare(0, a.size(), a) != 0 && a.compare(0, h.size(), h) != 0);
        check("executavel-dentro-do-app", std::string(p.exec_path).compare(0, a.size() + 9, a + "/current/") == 0);
    }

    // erros e saida zerada
    check("root-relativo", launch_plan(in("data", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot && zero(p));
    check("root-vazio", launch_plan(in("", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot && zero(p));
    check("root-nulo", launch_plan(in(nullptr, "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-com-barra-no-fim", launch_plan(in("/data/", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-com-barra-dupla", launch_plan(in("/a//b", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-com-ponto-ponto", launch_plan(in("/a/../b", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-com-ponto", launch_plan(in("/a/./b", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-so-duas-barras", launch_plan(in("//", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-com-espaco", launch_plan(in("/a b", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-com-quebra-de-linha", launch_plan(in("/a\nb", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    check("root-com-igual", launch_plan(in("/a=b", "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot);
    {
        const std::string ok = "/" + repeat('a', kLaunchRootMax - 1), big = "/" + repeat('a', kLaunchRootMax);
        check("root-de-1024-bytes-vale", launch_plan(in(ok.c_str(), "br.exemplo.app", 10000, repeat('b', kLaunchExecMax).c_str()), &p) == LaunchError::Ok);
        check("root-de-1025-bytes-recusado", launch_plan(in(big.c_str(), "br.exemplo.app", 10000, "bin/calc"), &p) == LaunchError::BadRoot && zero(p));
        const std::string longid = "br." + repeat('a', kLaunchIdMax - 3);
        check("pior-caso-cabe", launch_plan(in(ok.c_str(), longid.c_str(), 10000, repeat('b', kLaunchExecMax).c_str()), &p) == LaunchError::Ok);
    }
    {
        LaunchIn i = in("/", "br.exemplo.app", 10000, "bin/calc");
        i.cgroup_base = "relativo";
        check("cgroup-base-relativa", launch_plan(i, &p) == LaunchError::BadCgroupBase && zero(p));
        i.cgroup_base = "/a/../b";
        check("cgroup-base-com-ponto-ponto", launch_plan(i, &p) == LaunchError::BadCgroupBase);
        i.cgroup_base = nullptr;
        check("cgroup-base-nula", launch_plan(i, &p) == LaunchError::BadCgroupBase);
        i.cgroup_base = "/sys/fs/cgroup/";
        check("cgroup-base-com-barra-no-fim", launch_plan(i, &p) == LaunchError::BadCgroupBase);
    }

    // id
    for (const char* id : {"a.b", "br.exemplo.app", "a1.b_2.c3", "br.a.b.c.d.e"})
        check((std::string("id-vale-") + id).c_str(), launch_valid_id(id));
    for (const char* id : {"", "ab", "a", "A.b", "a.B", "a.-b", "a.b-c", "a..b", ".a.b", "a.b.", "a.1b", "1a.b", "a._b", "abc", "a b.c", "a.b/c", "a.b\n", "a.b\xC3\xA9", "../x.y", "a.b.."})
        check((std::string("id-recusado-") + id).c_str(), !launch_valid_id(id));
    check("id-nulo", !launch_valid_id(nullptr));
    {
        const std::string i64 = "br." + repeat('a', 61), i65 = "br." + repeat('a', 62);
        check("id-de-64-vale", launch_valid_id(i64.c_str()));
        check("id-de-65-recusado", !launch_valid_id(i65.c_str()));
    }
    check("id-ruim-no-plano", launch_plan(in("/", "br/exemplo", 10000, "bin/calc"), &p) == LaunchError::BadId && zero(p));

    // uid
    check("uid-9999", launch_plan(in("/", "br.exemplo.app", 9999, "bin/calc"), &p) == LaunchError::BadUid && zero(p));
    check("uid-0", launch_plan(in("/", "br.exemplo.app", 0, "bin/calc"), &p) == LaunchError::BadUid);
    check("uid-20000", launch_plan(in("/", "br.exemplo.app", 20000, "bin/calc"), &p) == LaunchError::BadUid);
    check("uid-max", launch_plan(in("/", "br.exemplo.app", 0xFFFFFFFFu, "bin/calc"), &p) == LaunchError::BadUid);
    check("uid-10000-e-19999-valem", launch_plan(in("/", "br.exemplo.app", 10000, "a"), &p) == LaunchError::Ok && launch_plan(in("/", "br.exemplo.app", 19999, "a"), &p) == LaunchError::Ok);

    // executable
    for (const char* e : {"a", "bin/calc", "bin/a.b-c_d", "a/b/c/d", "calc.bin", ".hidden", "a...b", "a/.b"})
        check((std::string("exe-vale-") + e).c_str(), launch_valid_executable(e));
    for (const char* e : {"", "/bin/calc", "../x", "bin/../x", "bin//x", "bin/", "./x", "x/.", "x/./y", "bin/Calc", "a b", "a\nb", "a\\b", "a:b", "..", ".", "a/..", "bin/calc\n", "%2e%2e/x"})
        check((std::string("exe-recusado-") + e).c_str(), !launch_valid_executable(e));
    check("exe-nulo", !launch_valid_executable(nullptr));
    {
        const std::string e128 = repeat('a', 128), e129 = repeat('a', 129);
        check("exe-de-128-vale", launch_valid_executable(e128.c_str()));
        check("exe-de-129-recusado", !launch_valid_executable(e129.c_str()));
    }
    check("exe-ruim-no-plano", launch_plan(in("/", "br.exemplo.app", 10000, "../x"), &p) == LaunchError::BadExecutable && zero(p));

    // MemTotal
    {
        LaunchIn i = in("/", "br.exemplo.app", 10000, "bin/calc");
        i.mem_total = kMemTotalMin - 1;
        check("memtotal-pequeno-demais", launch_plan(i, &p) == LaunchError::BadMemTotal && zero(p));
        i.mem_total = 0;
        check("memtotal-zero", launch_plan(i, &p) == LaunchError::BadMemTotal);
        i.mem_total = kMemTotalMax + 1;
        check("memtotal-grande-demais", launch_plan(i, &p) == LaunchError::BadMemTotal);
        i.mem_total = kMemTotalMin;
        check("memtotal-minimo-vale", launch_plan(i, &p) == LaunchError::Ok);
    }

    // ordem das checagens
    check("ordem-root-antes-de-tudo", launch_plan(in("x", "ruim", 1, "../"), &p) == LaunchError::BadRoot);
    {
        LaunchIn i = in("/", "ruim", 1, "../");
        i.cgroup_base = "x";
        check("ordem-base-antes-de-id", launch_plan(i, &p) == LaunchError::BadCgroupBase);
    }
    check("ordem-id-antes-de-uid", launch_plan(in("/", "ruim", 1, "../"), &p) == LaunchError::BadId);
    check("ordem-uid-antes-de-exe", launch_plan(in("/", "br.exemplo.app", 1, "../"), &p) == LaunchError::BadUid);

    // fuzzer: o que for aceito e seguro; nada quebra. Entradas boas com ruido de vez em quando.
    {
        bool ok = true;
        size_t accepted = 0, refused = 0;
        auto parts = [](const char* first, const char* rest, size_t max_parts, size_t max_len) {
            std::string s;
            const size_t np = 1 + rnd() % max_parts;
            for (size_t k = 0; k < np; k++) {
                if (k) s += '/';
                const size_t n = 1 + rnd() % max_len;
                for (size_t i = 0; i < n; i++) {
                    const char* a = i == 0 ? first : rest;
                    s += a[rnd() % strlen(a)];
                }
            }
            return s;
        };
        auto noise = [](std::string s) {
            if (rnd() % 3 != 0) return s;
            static const char* const bad[] = {"/", " ", ".", "\n", "A", "=", "\\", "..", "%", "//", "/./", "/../"};
            const char* piece = bad[rnd() % (sizeof bad / sizeof bad[0])];
            const size_t at = s.empty() ? 0 : rnd() % (s.size() + 1);
            s.insert(at, piece);
            return s;
        };
        for (int i = 0; i < 400000 && ok; i++) {
            std::string root = rnd() % 3 == 0 ? "/" : noise("/" + parts("ab", "ab_-9", 3, 4));
            std::string id = noise("br." + parts("ab", "ab_9", 1, 6) + (rnd() % 2 ? ".x1" : ""));
            std::string exe = noise(parts("ab9", "ab9_-.", 3, 5));
            LaunchIn li = in(root.c_str(), id.c_str(), rnd() % 10 == 0 ? uint32_t(rnd()) : uint32_t(10000 + rnd() % 10000), exe.c_str());
            li.mem_total = (rnd() % 8 == 0) ? rnd() % (200 * MiB) : 4096 * MiB;
            LaunchPlan lp;
            const LaunchError e = launch_plan(li, &lp);
            if (e != LaunchError::Ok) { refused++; ok = ok && zero(lp); continue; }
            accepted++;
            const std::string a = lp.app_dir, h = lp.home, x = lp.exec_path, c = lp.cgroup;
            const std::string pre = root == "/" ? "" : root;
            const bool c1 = a == pre + "/apps/" + id && h == pre + "/data/" + id && x == a + "/current/" + exe;
            const bool c2 = std::string(lp.env_home) == "HOME=" + h && c == "/sys/fs/cgroup/fso/app-" + std::to_string(li.uid);
            const bool c3 = x.find("/../") == std::string::npos && x.find("/./") == std::string::npos &&
                            (x.size() < 3 || x.compare(x.size() - 3, 3, "/..") != 0);
            const bool c4 = x.find("//") == std::string::npos && h.find("//") == std::string::npos && a.find("//") == std::string::npos;
            const bool c5 = x.find('\n') == std::string::npos && h.find('\n') == std::string::npos && x.find(' ') == std::string::npos;
            const bool c6 = lp.uid == li.uid && lp.gid == li.uid && li.uid >= 10000 && li.uid <= 19999;
            const bool c7 = lp.limits.mem_max > 0 && lp.limits.nofile == 32768;
            const bool c8 = launch_valid_id(id.c_str()) && launch_valid_executable(exe.c_str());
            const bool good = c1 && c2 && c3 && c4 && c5 && c6 && c7 && c8;
            if (!good) {
                printf("   c1..c8=%d%d%d%d%d%d%d%d caso ruim: root=[%s] id=[%s] exe=[%s] uid=%u exec_path=[%s] home=[%s]\n", c1, c2, c3, c4, c5, c6, c7, c8, root.c_str(), id.c_str(), exe.c_str(), li.uid, lp.exec_path, lp.home);
                ok = false;
            }
        }
        printf("   fuzzer: %zu aceitos, %zu recusados\n", accepted, refused);
        check("fuzzer-launch-seguro", ok);
        check("fuzzer-launch-cobre-aceitos-e-recusados", accepted > 20000 && refused > 20000);
    }

    if (failures) {
        printf("%d teste(s) falharam\n", failures);
        return 1;
    }
    printf("todos os testes passaram\n");
    return 0;
}
