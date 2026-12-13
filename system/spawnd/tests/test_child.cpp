// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Passo a passo do filho (child.h), com operacoes falsas.
#include "child.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <signal.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

namespace {

// Anota cada chamada; falha no passo `fail_at` (1..10) com `fail_err`.
struct Fake : ChildOps {
    std::string log;
    int fail_at = 0, fail_err = 0;
    int calls = 0;
    std::string ll_app, ll_home, cg, dir, path, argv0, env0;
    bool argv1_null = false, env1_null = false;
    uint32_t gid = 0, uid = 0;
    int keep = -1;

    int step(const char* name, int n) {
        log += name;
        log += ' ';
        calls++;
        return fail_at == n ? fail_err : 0;
    }
    int join_cgroup(const char* d) override { cg = d; return step("cg", 1); }
    int drop_groups() override { return step("grp", 2); }
    int set_gid(uint32_t g) override { gid = g; return step("gid", 3); }
    int set_uid(uint32_t u) override { uid = u; return step("uid", 4); }
    int drop_caps() override { return step("caps", 5); }
    int no_new_privs() override { return step("nnp", 6); }
    int close_fds(int k) override { keep = k; return step("close", 7); }
    int stdio_null() override { return step("null", 8); }
    int change_dir(const char* d) override { dir = d; return step("cd", 9); }
    int seccomp() override { return step("sec", 12); }
    int landlock(const LaunchPlan& p) override { ll_app = p.app_dir; ll_home = p.home; return step("ll", 11); }
    int exec(const char* p, char* const argv[], char* const envp[]) override {
        path = p;
        argv0 = argv[0] ? argv[0] : "";
        argv1_null = argv[1] == nullptr;
        env0 = envp[0] ? envp[0] : "";
        env1_null = envp[1] == nullptr;
        return step("exec", 10);
    }
};

LaunchPlan make_plan() {
    LaunchIn i;
    i.root = "/";
    i.cgroup_base = "/sys/fs/cgroup/fso";
    i.id = "br.exemplo.app";
    i.uid = 10042;
    i.executable = "bin/calc";
    i.mem_total = uint64_t(8192) << 20;
    LaunchPlan p;
    LaunchError e = launch_plan(i, &p);
    if (e != LaunchError::Ok) { printf("FALHOU plano de teste\n"); failures++; }
    return p;
}

struct Pipe {
    int r = -1, w = -1;
    Pipe() {
        int f[2];
        if (pipe2(f, O_CLOEXEC) == 0) { r = f[0]; w = f[1]; }
    }
    ~Pipe() { if (r >= 0) close(r); if (w >= 0) close(w); }
    void close_w() { close(w); w = -1; }
};

const char* kAll = "cg grp gid uid caps nnp close null cd ll sec exec ";

}  // namespace

int main() {
    const LaunchPlan plan = make_plan();

    // tudo certo: ordem, argumentos, sem aviso
    {
        Pipe p;
        Fake f;
        const ChildResult r = child_run(f, plan, p.w);
        check("ok-resultado", r.ok && r.err == 0);
        check("ok-ordem", f.log == kAll);
        check("ok-cgroup", f.cg == plan.cgroup);
        check("ok-gid-uid", f.gid == 10042 && f.uid == 10042);
        check("ok-close-guarda-o-cano", f.keep == p.w);
        check("ok-cwd-home", f.dir == plan.home);
        check("ok-exec-caminho", f.path == plan.exec_path);
        check("ok-argv-so-o-caminho", f.argv0 == plan.exec_path && f.argv1_null);
        check("ok-env-so-home", f.env0 == plan.env_home && f.env1_null);
        check("ok-env-comeca-com-HOME", f.env0.compare(0, 5, "HOME=") == 0);
        p.close_w();
        ChildStep s = ChildStep::Args;
        int e = 0;
        check("ok-pai-ve-fim-do-cano", child_read_report(p.r, &s, &e) == ReportKind::ExecOk);
    }

    // falha em cada passo: para ali, avisa o pai com passo e errno
    const char* prefix[] = {"", "cg ", "cg grp ", "cg grp gid ", "cg grp gid uid ", "cg grp gid uid caps ",
                            "cg grp gid uid caps nnp ", "cg grp gid uid caps nnp close ",
                            "cg grp gid uid caps nnp close null ", "cg grp gid uid caps nnp close null cd ", kAll,
                            "cg grp gid uid caps nnp close null cd ll ", "cg grp gid uid caps nnp close null cd ll sec "};
    // o passo 11 (Landlock) roda antes do 10 (Exec): o texto esperado de cada falha vem por aqui
    for (int k = 1; k <= 12; k++) {
        Pipe p;
        Fake f;
        f.fail_at = k;
        f.fail_err = 13 + k;
        const ChildResult r = child_run(f, plan, p.w);
        char nm[64];
        snprintf(nm, sizeof nm, "falha-%d-resultado", k);
        check(nm, !r.ok && int(r.step) == k && r.err == 13 + k);
        snprintf(nm, sizeof nm, "falha-%d-para-no-primeiro-erro", k);
        check(nm, f.log == prefix[k]);
        p.close_w();
        ChildStep s = ChildStep::Args;
        int e = 0;
        snprintf(nm, sizeof nm, "falha-%d-pai-recebe-passo-e-errno", k);
        check(nm, child_read_report(p.r, &s, &e) == ReportKind::Failed && int(s) == k && e == 13 + k);
    }

    // a ordem que importa para a seguranca, dita direto
    {
        Pipe p;
        Fake f;
        child_run(f, plan, p.w);
        const size_t cg = f.log.find("cg "), grp = f.log.find("grp "), gid = f.log.find("gid "),
                     uid = f.log.find("uid "), caps = f.log.find("caps "), nnp = f.log.find("nnp "), ex = f.log.find("exec ");
        check("cgroup-antes-de-largar-o-uid", cg < uid);
        check("grupos-e-gid-antes-do-uid", grp < gid && gid < uid);
        check("capabilities-zeradas-depois-do-uid-e-antes-do-exec", uid < caps && caps < ex);
        check("capabilities-zeradas-antes-do-no_new_privs", caps < nnp);
        check("no_new_privs-antes-do-exec", nnp < ex);
        check("nada-de-app-roda-antes-do-uid", f.log.find("exec ") > uid);
        const size_t cd = f.log.find("cd "), nul = f.log.find("null "), ll = f.log.find(" ll ");
        check("landlock-depois-do-no_new_privs", nnp < ll);
        check("landlock-depois-de-abrir-o-dev-null-e-da-pasta-de-trabalho", nul < ll && cd < ll);
        const size_t sec = f.log.find(" sec ");
        check("landlock-antes-do-exec", ll < ex);
        check("seccomp-depois-do-landlock-e-antes-do-exec", ll < sec && sec < ex);
        check("landlock-recebe-as-pastas-do-plano", f.ll_app == plan.app_dir && f.ll_home == plan.home);
    }

    // argumentos ruins: nenhum passo roda
    {
        for (int fd = -1; fd <= 2; fd++) {
            Fake f;
            const ChildResult r = child_run(f, plan, fd);
            char nm[48];
            snprintf(nm, sizeof nm, "fd-%d-recusado", fd);
            check(nm, !r.ok && r.step == ChildStep::Args && f.calls == 0);
        }
    }

    // cano com o fim sem leitor (pai sumiu): o filho ainda para e devolve o erro
    {
        Pipe p;
        close(p.r);
        p.r = -1;
        signal(SIGPIPE, SIG_IGN);
        Fake f;
        f.fail_at = 4;
        f.fail_err = EPERM;
        const ChildResult r = child_run(f, plan, p.w);
        check("sem-leitor-ainda-devolve-o-erro", !r.ok && r.step == ChildStep::SetUid && r.err == EPERM);
    }

    // codificacao
    {
        uint8_t b[kChildReportSize];
        child_report_encode(ChildStep::SetUid, 1, b);
        const uint8_t want[8] = {4, 0, 0, 0, 1, 0, 0, 0};
        check("codifica-little-endian", memcmp(b, want, 8) == 0);
        child_report_encode(ChildStep::Exec, 0x123, b);
        const uint8_t want2[8] = {10, 0, 0, 0, 0x23, 0x01, 0, 0};
        check("codifica-errno-grande", memcmp(b, want2, 8) == 0);
        ChildStep s;
        int e;
        check("decodifica-ida-e-volta", child_report_decode(b, 8, &s, &e) == ReportKind::Failed &&
                                            s == ChildStep::Exec && e == 0x123);
    }

    // decodificacao: tudo fora das regras e Garbled
    {
        ChildStep s = ChildStep::Args;
        int e = 0;
        uint8_t b[16] = {};
        check("decod-vazio-e-exec-ok", child_report_decode(b, 0, &s, &e) == ReportKind::ExecOk);
        bool all = true;
        for (size_t n = 1; n < 8; n++) all = all && child_report_decode(b, n, &s, &e) == ReportKind::Garbled;
        check("decod-curto-e-garbled", all);
        check("decod-longo-e-garbled", child_report_decode(b, 9, &s, &e) == ReportKind::Garbled);
        auto mk = [&](uint32_t st, uint32_t er) {
            for (int i = 0; i < 4; i++) { b[i] = uint8_t(st >> (8 * i)); b[4 + i] = uint8_t(er >> (8 * i)); }
        };
        mk(0, 5);
        check("decod-passo-0-garbled", child_report_decode(b, 8, &s, &e) == ReportKind::Garbled);
        mk(13, 5);
        check("decod-passo-13-garbled", child_report_decode(b, 8, &s, &e) == ReportKind::Garbled);
        mk(0xFFFFFFFFu, 5);
        check("decod-passo-enorme-garbled", child_report_decode(b, 8, &s, &e) == ReportKind::Garbled);
        mk(3, 0);
        check("decod-errno-0-garbled", child_report_decode(b, 8, &s, &e) == ReportKind::Garbled);
        mk(3, 4096);
        check("decod-errno-4096-garbled", child_report_decode(b, 8, &s, &e) == ReportKind::Garbled);
        mk(3, 0xFFFFFFFFu);
        check("decod-errno-enorme-garbled", child_report_decode(b, 8, &s, &e) == ReportKind::Garbled);
        mk(3, 4095);
        check("decod-errno-4095-ok", child_report_decode(b, 8, &s, &e) == ReportKind::Failed && e == 4095);
        mk(1, 1);
        check("decod-passo-1-ok", child_report_decode(b, 8, &s, &e) == ReportKind::Failed && s == ChildStep::JoinCgroup);
        mk(12, 5);
        check("decod-passo-12-seccomp-ok", child_report_decode(b, 8, &s, &e) == ReportKind::Failed && s == ChildStep::Seccomp);
        mk(11, 5);
        check("decod-passo-11-landlock-ok", child_report_decode(b, 8, &s, &e) == ReportKind::Failed && s == ChildStep::Landlock);
        mk(10, 1);
        check("decod-passo-10-ok", child_report_decode(b, 8, &s, &e) == ReportKind::Failed && s == ChildStep::Exec);
        mk(5, 1);
        check("decod-passo-5-e-DropCaps", child_report_decode(b, 8, &s, &e) == ReportKind::Failed && s == ChildStep::DropCaps);
    }

    // leitura do cano: pedacos, cano fechado de lado, lixo
    {
        Pipe p;
        uint8_t b[kChildReportSize];
        child_report_encode(ChildStep::NoNewPrivs, EPERM, b);
        check("cano-escreve-3", write(p.w, b, 3) == 3);  // so parte do aviso, depois fim
        p.close_w();
        ChildStep s = ChildStep::Args;
        int e = 0;
        check("cano-aviso-pela-metade-garbled", child_read_report(p.r, &s, &e) == ReportKind::Garbled);
    }
    {
        Pipe p;
        uint8_t b[kChildReportSize];
        child_report_encode(ChildStep::NoNewPrivs, EPERM, b);
        check("cano-escreve-16", write(p.w, b, 8) == 8 && write(p.w, b, 8) == 8);  // lixo a mais: so os 8 primeiros contam
        p.close_w();
        ChildStep s = ChildStep::Args;
        int e = 0;
        check("cano-so-le-8-bytes", child_read_report(p.r, &s, &e) == ReportKind::Failed &&
                                        s == ChildStep::NoNewPrivs && e == EPERM);
    }
    {
        ChildStep s;
        int e;
        check("cano-fd-ruim-e-ioerror", child_read_report(-1, &s, &e) == ReportKind::IoError);
    }

    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
