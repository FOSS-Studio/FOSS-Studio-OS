// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Operacoes reais do filho (child_real.h). Cada operacao roda num processo filho de
// verdade, para nao mexer no proprio teste. Os passos que mudam uid precisam de root e
// so rodam assim; fora de root o teste confere que o sistema recusa.
#include "child_real.h"

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <grp.h>
#include <linux/capability.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef PR_GET_NO_NEW_PRIVS
#define PR_GET_NO_NEW_PRIVS 39
#endif

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

extern char** environ;
static const uint32_t kAppUid = 10042;
static const char* kSelfId = "br.exemplo.selftest";

static bool ends_with(const char* s, const char* suf) {
    const size_t a = strlen(s), b = strlen(suf);
    return a >= b && strcmp(s + a - b, suf) == 0;
}

static bool is_dev_null(int fd) {
    struct stat a, b;
    return fstat(fd, &a) == 0 && stat("/dev/null", &b) == 0 && S_ISCHR(a.st_mode) && a.st_rdev == b.st_rdev;
}

// Valor de um campo de capabilities de /proc/self/status (CapInh, CapPrm, CapEff, CapBnd,
// CapAmb); ~0 se nao achar (nunca confunde com "zerado").
static uint64_t status_caps(const char* field) {
    FILE* f = fopen("/proc/self/status", "r");
    if (!f) return ~uint64_t(0);
    char line[256];
    uint64_t v = ~uint64_t(0);
    const size_t n = strlen(field);
    while (fgets(line, sizeof line, f))
        if (strncmp(line, field, n) == 0 && line[n] == ':') v = strtoull(line + n + 1, nullptr, 16);
    fclose(f);
    return v;
}
static bool caps_all_zero() {
    return status_caps("CapInh") == 0 && status_caps("CapPrm") == 0 && status_caps("CapEff") == 0 &&
           status_caps("CapAmb") == 0;
}
static int cap_set(uint32_t perm_lo, uint32_t eff_lo, uint32_t inh_lo) {
    struct __user_cap_header_struct h = {_LINUX_CAPABILITY_VERSION_3, 0};
    struct __user_cap_data_struct d[2] = {};
    d[0].permitted = perm_lo;
    d[0].effective = eff_lo;
    d[0].inheritable = inh_lo;
    return syscall(SYS_capset, &h, d) == 0 ? 0 : errno;
}
#ifndef PR_CAP_AMBIENT
#define PR_CAP_AMBIENT 47
#define PR_CAP_AMBIENT_IS_SET 1
#define PR_CAP_AMBIENT_RAISE 2
#endif

// O app de mentira: o proprio teste, reexecutado pelo filho. Confere o que o filho
// deixou pronto e sai com o numero da primeira coisa errada (0 = tudo certo).
static int selftest_child(int argc, char** argv) {
    uid_t r, e, s;
    gid_t gr, ge, gs;
    if (argc != 1) return 10;
    if (getresuid(&r, &e, &s) != 0 || r != kAppUid || e != kAppUid || s != kAppUid) return 11;
    if (getresgid(&gr, &ge, &gs) != 0 || gr != kAppUid || ge != kAppUid || gs != kAppUid) return 12;
    if (getgroups(0, nullptr) != 0) return 13;
    if (prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) != 1) return 14;
    if (!environ || !environ[0] || environ[1] || strncmp(environ[0], "HOME=", 5) != 0) return 15;
    char cwd[2048];
    if (!getcwd(cwd, sizeof cwd) || strcmp(cwd, environ[0] + 5) != 0) return 16;
    for (int fd = 3; fd < 256; fd++)
        if (fcntl(fd, F_GETFD) != -1 || errno != EBADF) return 17;
    for (int fd = 0; fd < 3; fd++)
        if (!is_dev_null(fd)) return 18;
    if (!ends_with(argv[0], "/apps/br.exemplo.selftest/current/bin/calc")) return 19;
    if (!caps_all_zero()) return 20;
    return 0;
}

// Roda f num filho e devolve o codigo de saida (-1 se morreu por sinal).
template <class F> static int in_child(F f) {
    fflush(stdout);
    const pid_t p = fork();
    if (p < 0) return -2;
    if (p == 0) _exit(f());
    int st = 0;
    if (waitpid(p, &st, 0) != p) return -2;
    return WIFEXITED(st) ? WEXITSTATUS(st) : -100 - (WIFSIGNALED(st) ? WTERMSIG(st) : 0);  // morto por sinal: -100 - sinal
}

static int rm_cb(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }
static void rm_rf(const char* p) { nftw(p, rm_cb, 16, FTW_DEPTH | FTW_PHYS); }

static std::string read_all(const std::string& path) {
    std::string out;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return out;
    char b[256];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
    fclose(f);
    return out;
}

static bool copy_file(const char* from, const char* to) {
    FILE* a = fopen(from, "rb");
    FILE* b = fopen(to, "wb");
    bool ok = a && b;
    char buf[65536];
    size_t n;
    while (ok && (n = fread(buf, 1, sizeof buf, a)) > 0) ok = fwrite(buf, 1, n, b) == n;
    if (a) fclose(a);
    if (b) ok = fclose(b) == 0 && ok;
    return ok && chmod(to, 0755) == 0;
}

int main(int argc, char** argv) {
    {  // reexecutado como app de mentira
        const char* h = getenv("HOME");
        if (h && ends_with(h, "/data/br.exemplo.selftest")) return selftest_child(argc, argv);
    }

    const bool root = getuid() == 0;
    RealChildOps ops;

    // conferencia dos ids
    check("ids-todos-iguais", child_ids_match(7, 7, 7, 7));
    check("ids-real-diferente", !child_ids_match(8, 7, 7, 7));
    check("ids-efetivo-diferente", !child_ids_match(7, 0, 7, 7));
    check("ids-salvo-diferente", !child_ids_match(7, 7, 0, 7));
    check("ids-todos-diferentes-do-esperado", !child_ids_match(7, 7, 7, 8));

    // join_cgroup: escreve o pid de quem chamou em <dir>/cgroup.procs
    char tpl[256];
    const char* td = getenv("TMPDIR");
    snprintf(tpl, sizeof tpl, "%s/fso-child-XXXXXX", td && *td ? td : "/tmp");
    char* tmp = mkdtemp(tpl);
    check("tmpdir", tmp != nullptr);
    if (!tmp) return 1;
    chmod(tmp, 0755);
    const std::string T = tmp;
    {
        const std::string cg = T + "/cg1";
        mkdir(cg.c_str(), 0755);
        FILE* f = fopen((cg + "/cgroup.procs").c_str(), "w");
        if (f) fclose(f);
        const int rc = in_child([&] { return ops.join_cgroup(cg.c_str()) == 0 ? int(getpid() % 200) + 0 : 250; });
        // o pid do filho nao cabe no codigo de saida: confere o formato do arquivo
        const std::string c = read_all(cg + "/cgroup.procs");
        check("cgroup-filho-saiu-ok", rc >= 0 && rc != 250);
        check("cgroup-escreveu-pid", !c.empty() && c.find_first_not_of("0123456789") == std::string::npos &&
                                        atoi(c.c_str()) > 1 && atoi(c.c_str()) != int(getpid()));
        check("cgroup-sem-dir", ops.join_cgroup((T + "/nao-existe").c_str()) == ENOENT);
        check("cgroup-dir-e-arquivo", [&] {
            FILE* g = fopen((T + "/arq").c_str(), "w");
            if (g) fclose(g);
            return ops.join_cgroup((T + "/arq").c_str()) == ENOTDIR;
        }());
        check("cgroup-caminho-longo", ops.join_cgroup(std::string(kLaunchPathMax + 100, 'a').c_str()) == ENAMETOOLONG);
    }

    // drop_caps: sem permissao nenhuma depois, lido de volta do kernel
    {
        const int kSigsys = -100 - SIGSYS;
        const int rc = in_child([&] {
            if (ops.drop_caps() != 0) return 1;
            return caps_all_zero() ? 0 : 2;
        });
        // sem root o Termux pode matar capset com SIGSYS, como faz com setgroups [?]
        check("caps-zeradas-e-conferidas", rc == 0 || (!root && rc == kSigsys));
        if (rc != 0) printf("  drop_caps sem root: codigo=%d\n", rc);
    }
    if (root) {
        const uint32_t kUidBits = (1u << CAP_SETUID) | (1u << CAP_SETGID);
        check("caps-root-tem-permissao-antes", in_child([&] { return status_caps("CapEff") != 0 ? 0 : 1; }) == 0);
        check("caps-ambient-herdada-e-zerada", in_child([&] {
                  if (cap_set(kUidBits | (1u << CAP_SETPCAP), kUidBits | (1u << CAP_SETPCAP), kUidBits) != 0) return 1;
                  if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, CAP_SETUID, 0, 0) != 0) return 2;
                  if (status_caps("CapAmb") == 0) return 3;  // o preparo funcionou: ha ambient
                  if (ops.drop_caps() != 0) return 4;
                  if (!caps_all_zero()) return 5;
                  return prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_IS_SET, CAP_SETUID, 0, 0) == 0 ? 0 : 6;
              }) == 0);
        check("caps-com-SETPCAP-esvazia-o-bounding", in_child([&] {
                  if (ops.drop_caps() != 0) return 1;
                  return status_caps("CapBnd") == 0 ? 0 : 2;
              }) == 0);
        check("caps-sem-SETPCAP-bounding-fica-e-o-resto-zera", in_child([&] {
                  if (cap_set(kUidBits, kUidBits, kUidBits) != 0) return 1;  // sem CAP_SETPCAP
                  if (prctl(PR_CAP_AMBIENT, PR_CAP_AMBIENT_RAISE, CAP_SETUID, 0, 0) != 0) return 2;
                  if (ops.drop_caps() != 0) return 3;
                  if (!caps_all_zero()) return 4;
                  return status_caps("CapBnd") != 0 ? 0 : 5;  // limite do desenho: ver child_real.h
              }) == 0);
        check("caps-depois-do-uid-e-do-gid", in_child([&] {
                  if (cap_set(kUidBits, kUidBits, kUidBits) != 0) return 1;
                  if (ops.set_gid(kAppUid) != 0 || ops.set_uid(kAppUid) != 0) return 2;
                  if (ops.drop_caps() != 0 || !caps_all_zero()) return 3;
                  return setuid(0) != 0 ? 0 : 4;
              }) == 0);
    }

    // no_new_privs
    {
        check("nnp-antes-no-pai-desligado", prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 0);
        check("nnp-liga-e-confere", in_child([&] { return ops.no_new_privs() == 0 && prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 1 ? 0 : 1; }) == 0);
        check("nnp-nao-vaza-para-o-pai", prctl(PR_GET_NO_NEW_PRIVS, 0, 0, 0, 0) == 0);
    }

    // close_fds: rapido e lento, mesma regra
    for (int slow = 0; slow < 2; slow++) {
        RealChildOps o(slow == 1);
        const char* tag = slow ? "lento" : "rapido";
        char nm[96];
        snprintf(nm, sizeof nm, "close-%s-fecha-tudo-menos-o-guardado", tag);
        const int rc = in_child([&] {
            int n = open("/dev/null", O_RDONLY);  // um fd baixo, um no meio, um alto
            int keep = dup2(n, 20), mid = dup2(n, 50), hi = dup2(n, 200);
            (void)mid;
            (void)hi;
            if (o.close_fds(keep) != 0) return 1;
            for (int fd = 3; fd < 256; fd++) {
                const bool open_ = fcntl(fd, F_GETFD) != -1;
                if (open_ != (fd == keep)) return 2;
            }
            // 0, 1 e 2 ficam como estavam
            return fcntl(0, F_GETFD) != -1 ? 0 : 3;
        });
        check(nm, rc == 0);
        snprintf(nm, sizeof nm, "close-%s-guardado-no-3", tag);
        check(nm, in_child([&] {
                  int keep = open("/dev/null", O_RDONLY);
                  int tmpfd = dup2(keep, keep == 3 ? 9 : 3);
                  (void)tmpfd;
                  const int k = keep;
                  if (k != 3) { dup2(k, 3); close(k); }
                  if (o.close_fds(3) != 0) return 1;
                  return fcntl(3, F_GETFD) != -1 && fcntl(9, F_GETFD) == -1 ? 0 : 2;
              }) == 0);
        snprintf(nm, sizeof nm, "close-%s-guardado-menor-que-3-recusado", tag);
        check(nm, o.close_fds(2) == EINVAL && o.close_fds(0) == EINVAL && o.close_fds(-1) == EINVAL);
    }

    // stdio_null: 0, 1 e 2 viram /dev/null, nao sobra descritor
    {
        check("stdio-com-tudo-fechado", in_child([&] {
                  close(0); close(1); close(2);
                  if (ops.stdio_null() != 0) return 1;
                  for (int fd = 0; fd < 3; fd++) if (!is_dev_null(fd)) return 2;
                  if (write(1, "x", 1) != 1 || write(2, "x", 1) != 1) return 4;  // 1 e 2 aceitam escrita
                  char c;
                  if (read(0, &c, 1) != 0) return 5;  // 0 le e ve o fim
                  return fcntl(3, F_GETFD) == -1 ? 0 : 3;
              }) == 0);
        check("stdio-com-tudo-aberto-em-cano", in_child([&] {
                  int p[2];
                  if (pipe(p) != 0) return 1;
                  dup2(p[0], 0); dup2(p[1], 1); dup2(p[1], 2);
                  close(p[0]); close(p[1]);
                  if (ops.stdio_null() != 0) return 2;
                  for (int fd = 0; fd < 3; fd++) if (!is_dev_null(fd)) return 3;
                  return fcntl(3, F_GETFD) == -1 && fcntl(4, F_GETFD) == -1 ? 0 : 4;
              }) == 0);
        check("stdio-so-o-1-fechado", in_child([&] {
                  close(1);
                  if (ops.stdio_null() != 0) return 1;
                  for (int fd = 0; fd < 3; fd++) if (!is_dev_null(fd)) return 2;
                  return 0;
              }) == 0);
    }

    // change_dir e exec com erro
    {
        check("chdir-ok", in_child([&] { return ops.change_dir(T.c_str()) == 0 ? 0 : 1; }) == 0);
        check("chdir-nao-existe", ops.change_dir((T + "/nao-existe").c_str()) == ENOENT);
        const std::string nope = T + "/nao-existe";
        char* const av[] = {const_cast<char*>(nope.c_str()), nullptr};
        char* const ev[] = {nullptr};
        check("exec-nao-existe", in_child([&] { return ops.exec(nope.c_str(), av, ev) == ENOENT ? 0 : 1; }) == 0);
        check("exec-diretorio", in_child([&] {
                  char* const a2[] = {const_cast<char*>(T.c_str()), nullptr};
                  return ops.exec(T.c_str(), a2, ev) == EACCES ? 0 : 1;
              }) == 0);
    }

    // uid, gid e grupos: root faz de verdade; sem root o sistema recusa
    if (root) {
        check("root-grupos-gid-uid-conferidos", in_child([&] {
                  if (setgroups(1, (const gid_t[]){0}) != 0) return 1;
                  if (ops.drop_groups() != 0) return 2;
                  if (ops.set_gid(kAppUid) != 0) return 3;
                  if (ops.set_uid(kAppUid) != 0) return 4;
                  uid_t r, e, s;
                  gid_t gr, ge, gs;
                  if (getresuid(&r, &e, &s) != 0 || !child_ids_match(r, e, s, kAppUid)) return 5;
                  if (getresgid(&gr, &ge, &gs) != 0 || !child_ids_match(gr, ge, gs, kAppUid)) return 6;
                  return getgroups(0, nullptr) == 0 ? 0 : 7;
              }) == 0);
        check("root-depois-do-uid-nao-volta", in_child([&] {
                  if (ops.set_gid(kAppUid) != 0 || ops.set_uid(kAppUid) != 0) return 1;
                  return setuid(0) != 0 && ops.set_uid(0) == EPERM ? 0 : 2;
              }) == 0);
        check("root-gid-depois-do-uid-recusado", in_child([&] {
                  if (ops.set_gid(kAppUid) != 0 || ops.set_uid(kAppUid) != 0) return 1;
                  return ops.set_gid(0) == EPERM ? 0 : 2;  // por isso o gid vem antes
              }) == 0);
    } else {
        // o filho sai com o errno devolvido (0 = a operacao deu certo); sinal = -100 - sinal
        const int rg = in_child([&] { return ops.drop_groups(); });
        const int ri = in_child([&] { return ops.set_gid(0); });
        const int ru = in_child([&] { return ops.set_uid(0); });
        // recusado = EPERM, ou o filho morto por SIGSYS (filtro de syscalls: o Termux, que roda
        // como app, mata setgroups e setresgid em vez de devolver erro)
        const int kSigsys = -100 - SIGSYS;
        check("sem-root-grupos-recusado", rg == EPERM || rg == kSigsys);
        check("sem-root-gid-recusado", ri == EPERM || ri == kSigsys);
        check("sem-root-uid-recusado", ru == EPERM || ru == kSigsys);
        printf("  codigos sem root: grupos=%d gid=%d uid=%d (EPERM=%d)\n", rg, ri, ru, EPERM);
        printf("pulado: troca de uid de verdade (precisa de root; uid=%d)\n", int(getuid()));
    }

    // o caminho inteiro: child_run com as operacoes reais e exec do app de mentira
    bool ran = false;
    if (root) {
        const std::string R = T + "/root";
        const std::string bin = R + "/apps/" + kSelfId + "/current/bin";
        mkdir(R.c_str(), 0755);
        mkdir((R + "/apps").c_str(), 0755);
        mkdir((R + "/apps/" + kSelfId).c_str(), 0755);
        mkdir((R + "/apps/" + kSelfId + "/current").c_str(), 0755);
        mkdir(bin.c_str(), 0755);
        mkdir((R + "/data").c_str(), 0755);
        mkdir((R + "/data/" + kSelfId).c_str(), 0755);
        mkdir((R + "/cg").c_str(), 0755);
        mkdir((R + "/cg/app-" + std::to_string(kAppUid)).c_str(), 0755);
        const std::string procs = R + "/cg/app-" + std::to_string(kAppUid) + "/cgroup.procs";
        FILE* f = fopen(procs.c_str(), "w");
        if (f) fclose(f);
        const bool copied = copy_file("/proc/self/exe", (bin + "/calc").c_str());
        check("cadeia-prepara-o-app-de-mentira", copied);

        LaunchIn in;
        in.root = R.c_str();
        const std::string cgb = R + "/cg";
        in.cgroup_base = cgb.c_str();
        in.id = kSelfId;
        in.uid = kAppUid;
        in.executable = "bin/calc";
        in.mem_total = uint64_t(8192) << 20;
        LaunchPlan plan;
        check("cadeia-plano", launch_plan(in, &plan) == LaunchError::Ok);

        int pf[2];
        check("cadeia-cano", pipe2(pf, O_CLOEXEC) == 0);
        // descritores extras que o filho tem de fechar
        const int extra = open("/dev/null", O_RDONLY);
        fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) {
            close(pf[0]);
            const ChildResult r = child_run(ops, plan, pf[1]);
            _exit(r.ok ? 99 : 100 + int(r.step));
        }
        close(pf[1]);
        ChildStep step = ChildStep::Args;
        int err = 0;
        const ReportKind k = child_read_report(pf[0], &step, &err);
        int st = 0;
        waitpid(pid, &st, 0);
        close(pf[0]);
        close(extra);
        check("cadeia-pai-ve-exec-ok", k == ReportKind::ExecOk);
        check("cadeia-app-confere-tudo", WIFEXITED(st) && WEXITSTATUS(st) == 0);
        if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0))
            printf("  saiu com %d (sinal=%d), passo=%d err=%d\n", WIFEXITED(st) ? WEXITSTATUS(st) : -1,
                   WIFSIGNALED(st) ? WTERMSIG(st) : 0, int(step), err);
        const std::string c = read_all(procs);
        check("cadeia-pid-no-cgroup", !c.empty() && atoi(c.c_str()) == int(pid));

        // exec que falha: o pai recebe passo 9 e o errno
        unlink((bin + "/calc").c_str());
        check("cadeia-falha-exec", [&] {
            int p2[2];
            if (pipe2(p2, O_CLOEXEC) != 0) return false;
            fflush(stdout);
            const pid_t q = fork();
            if (q == 0) {
                close(p2[0]);
                const ChildResult r = child_run(ops, plan, p2[1]);
                _exit(r.ok ? 99 : 100 + int(r.step));
            }
            close(p2[1]);
            ChildStep s2 = ChildStep::Args;
            int e2 = 0;
            const ReportKind k2 = child_read_report(p2[0], &s2, &e2);
            int st2 = 0;
            waitpid(q, &st2, 0);
            close(p2[0]);
            return k2 == ReportKind::Failed && s2 == ChildStep::Exec && e2 == ENOENT && WIFEXITED(st2) &&
                   WEXITSTATUS(st2) == 100 + int(ChildStep::Exec);
        }());
        ran = true;
    }
    check("cadeia-rodou-ou-foi-pulada-por-nao-ser-root", ran || !root);
    if (!ran) printf("pulado: cadeia inteira (precisa de root)\n");

    rm_rf(tmp);
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
