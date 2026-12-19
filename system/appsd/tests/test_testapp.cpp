// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// testapp/: o instalador de teste deixa a raiz como o appsd e o spawnd esperam, e o app de teste
// escreve o relatorio e fica vivo.
#include "testapp_install.h"

#include "appreg.h"
#include "fixture.h"
#include "lookup.h"  // ../spawnd

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
static int64_t now_ms() {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return int64_t(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
}
static bool is_mode(const std::string& p, mode_t type, mode_t mode) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && (st.st_mode & S_IFMT) == type && (st.st_mode & 07777) == mode;
}
static std::string slurp(const std::string& p) {
    std::string s;
    const int fd = open(p.c_str(), O_RDONLY);
    if (fd < 0) return s;
    char b[4096];
    ssize_t n;
    while ((n = read(fd, b, sizeof b)) > 0) s.append(b, size_t(n));
    close(fd);
    return s;
}
static bool err_is(const char* e, const char* part) { return e && strstr(e, part); }

static int run(const std::string& bin, std::vector<std::string> args, std::string* out) {
    int po[2];
    (void)!pipe(po);
    const pid_t pid = fork();
    if (pid == 0) {
        dup2(po[1], 1);
        dup2(po[1], 2);
        close(po[0]);
        std::vector<char*> av;
        av.push_back(const_cast<char*>(bin.c_str()));
        for (auto& a : args) av.push_back(const_cast<char*>(a.c_str()));
        av.push_back(nullptr);
        execv(bin.c_str(), av.data());
        _exit(127);
    }
    close(po[1]);
    out->clear();
    char b[512];
    ssize_t n;
    while ((n = read(po[0], b, sizeof b)) > 0) out->append(b, size_t(n));
    close(po[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    return WIFEXITED(st) ? WEXITSTATUS(st) : 99;
}

int main(int, char** argv) {
    std::string dirbin = argv[0];
    const size_t sl = dirbin.rfind('/');
    dirbin = sl == std::string::npos ? "." : dirbin.substr(0, sl);
    const std::string app = dirbin + "/testapp", inst = dirbin + "/testapp-install";

    char r[256];
    if (!fx_new_root(r, sizeof r)) { check("raiz-temporaria", false); return 1; }
    const std::string R = r;
    umask(077);  // o instalador nao pode depender do umask

    // --- a biblioteca
    check("instala", testapp_install(r, "br.t.demo", 10000, app.c_str(), "") == nullptr);
    AppMeta m;
    check("o-appsd-enxerga", registry_app_lookup(r, 10000, &m) && m.bg_declared == 0);
    check("exe-0755-e-pasta-de-dados-0777", is_mode(R + "/apps/br.t.demo/current/bin/app", S_IFREG, 0755) &&
                                                is_mode(R + "/data/br.t.demo", S_IFDIR, 0777) &&
                                                is_mode(R + "/apps/br.t.demo/current/bin", S_IFDIR, 0755) && is_mode(R + "/apps", S_IFDIR, 0755));
    {  // o mesmo caminho que o spawnd calcula a partir do uid (registro + manifesto guardado)
        LaunchPlan p;
        check("o-spawnd-acha-o-executavel-e-o-home",
              launch_for_uid(r, "/cg", 10000, uint64_t(2048) << 20, &p) == LaunchForUid::Ok && access(p.exec_path, X_OK) == 0 &&
                  is_mode(p.home, S_IFDIR, 0777) && strcmp(p.exec_path + strlen(p.exec_path) - 8, "/bin/app") == 0);
    }
    check("com-permissao", testapp_install(r, "br.t.musica", 10001, app.c_str(), "background.audio\nbackground.transfer\n") == nullptr &&
                               registry_app_lookup(r, 10001, &m) && m.bg_declared == 3);
    check("instalar-de-novo-e-ok", testapp_install(r, "br.t.demo", 10000, app.c_str(), "background.audio\n") == nullptr &&
                                       registry_app_lookup(r, 10000, &m) && m.bg_declared == 1);

    {  // o nome que o launcher mostra, e o app que vira o home
        uint32_t u = 0;
        char n[kBgNameField];
        check("nome-padrao-e-teste", registry_next_app(r, 9999, &u, n, sizeof n) && u == 10000 && strcmp(n, "Teste") == 0);
        check("instala-como-launcher", testapp_install(r, "br.t.home", 10093, app.c_str(), "[action.home]\n", "Launcher") == nullptr &&
                                           registry_next_app(r, 10001, &u, n, sizeof n) && u == 10093 && strcmp(n, "Launcher") == 0);
        check("sem-o-arquivo-nao-e-home", !registry_is_home(r, 10093));
        check("com-o-arquivo-e-home", fx_write_home(r, "10093\n", 0644) && registry_is_home(r, 10093) && !registry_is_home(r, 10000));
        check("nome-com-acento", testapp_install(r, "br.t.acento", 10094, app.c_str(), "", "Configura\xC3\xA7\xC3\xB5" "es") == nullptr &&
                                     registry_next_app(r, 10093, &u, n, sizeof n) && u == 10094 && strcmp(n, "Configura\xC3\xA7\xC3\xB5" "es") == 0);
        check("nome-com-aspas-recusado", err_is(testapp_install(r, "br.t.x", 10095, app.c_str(), "", "a\"b"), "nome"));
        check("nome-com-barra-invertida-recusado", err_is(testapp_install(r, "br.t.x", 10095, app.c_str(), "", "a\\b"), "nome"));
        check("nome-com-quebra-de-linha-recusado", err_is(testapp_install(r, "br.t.x", 10095, app.c_str(), "", "a\nb"), "nome"));
        check("nome-vazio-recusado", err_is(testapp_install(r, "br.t.x", 10095, app.c_str(), "", ""), "nome"));
        check("nome-comprido-demais-recusado", err_is(testapp_install(r, "br.t.x", 10095, app.c_str(), "", std::string(101, 'a').c_str()), "nome"));
    }

    // --- recusas
    check("uid-baixo", err_is(testapp_install(r, "br.t.x", 9999, app.c_str(), ""), "uid"));
    check("uid-alto", err_is(testapp_install(r, "br.t.x", 20000, app.c_str(), ""), "uid"));
    check("id-com-barra", err_is(testapp_install(r, "a/b", 10002, app.c_str(), ""), "id"));
    check("id-com-ponto-ponto", err_is(testapp_install(r, "a..b", 10002, app.c_str(), ""), "id"));
    check("id-comeca-com-ponto", err_is(testapp_install(r, ".x", 10002, app.c_str(), ""), "id"));
    check("id-maiuscula", err_is(testapp_install(r, "Br.T", 10002, app.c_str(), ""), "id"));
    check("id-vazio-e-nulo", err_is(testapp_install(r, "", 10002, app.c_str(), ""), "id") && err_is(testapp_install(r, nullptr, 10002, app.c_str(), ""), "id"));
    check("raiz-relativa", err_is(testapp_install("relativa", "br.t.x", 10002, app.c_str(), ""), "absoluto"));
    check("raiz-nula", err_is(testapp_install(nullptr, "br.t.x", 10002, app.c_str(), ""), "absoluto"));
    check("raiz-que-nao-existe", err_is(testapp_install((R + "/nao-existe").c_str(), "br.t.x", 10002, app.c_str(), ""), "raiz"));
    {
        const std::string file = R + "/arquivo";
        close(open(file.c_str(), O_WRONLY | O_CREAT, 0644));
        const char* e = testapp_install(file.c_str(), "br.t.x", 10002, app.c_str(), "");
        check("raiz-que-e-arquivo", err_is(e, "a raiz nao existe"));
    }
    check("sem-executavel", err_is(testapp_install(r, "br.t.x", 10002, "", ""), "executavel") && err_is(testapp_install(r, "br.t.x", 10002, nullptr, ""), "executavel"));
    check("executavel-que-nao-existe", err_is(testapp_install(r, "br.t.x", 10002, (R + "/nada").c_str(), ""), "executavel"));
    check("executavel-que-e-pasta", err_is(testapp_install(r, "br.t.x", 10002, r, ""), "executavel"));
    check("recusa-nao-deixa-registro", !registry_app_lookup(r, 10002, &m));

    // --- a linha de comando
    std::string out;
    check("cli-sem-args-2", run(inst, {}, &out) == 2 && out.find("uso:") == 0);
    check("cli-sem-executavel-2", run(inst, {r, "br.t.c", "10004"}, &out) == 2 && out.find("uso:") == 0);
    check("cli-uid-ruim-2", run(inst, {r, "br.t.c", "10x", app}, &out) == 2 && run(inst, {r, "br.t.c", "", app}, &out) == 2);
    check("cli-erro-1", run(inst, {r, "br.t.c", "5", app}, &out) == 1 && out.find("testapp-install:") == 0);
    {
        uint32_t u = 0;
        char n[kBgNameField];
        check("cli-com-nome", run(inst, {"-n", "Meu App", r, "br.t.cli2", "10097", app, "[action.home]"}, &out) == 0 &&
                                  registry_next_app(r, 10096, &u, n, sizeof n) && u == 10097 && strcmp(n, "Meu App") == 0);
        check("cli-nome-sem-valor-e-uso", run(inst, {"-n"}, &out) == 2 && out.find("uso:") == 0);
        check("cli-nome-ruim-1", run(inst, {"-n", "a\"b", r, "br.t.cli3", "10098", app}, &out) == 1);
    }
    check("cli-ok-0", run(inst, {r, "br.t.cli", "10003", app, "background.audio"}, &out) == 0 && out.find("instalado como uid 10003") != std::string::npos &&
                          registry_app_lookup(r, 10003, &m) && m.bg_declared == 1);
    check("cli-permissao-demais-2", run(inst, {r, "br.t.c", "10004", app, std::string(300, 'a'), std::string(300, 'b')}, &out) == 2);

    // --- o app de teste
    {
        const std::string home = R + "/data/br.t.demo";
        const pid_t pid = fork();
        if (pid == 0) {
            setenv("HOME", home.c_str(), 1);
            execl(app.c_str(), app.c_str(), (char*)nullptr);
            _exit(127);
        }
        std::string proof;
        const int64_t end = now_ms() + 4000;
        while (now_ms() < end && (proof = slurp(home + "/proof.txt")).empty()) usleep(10000);
        check("app-escreve-o-relatorio", !proof.empty());
        char want[64];
        snprintf(want, sizeof want, "pid: %ld\n", long(pid));
        check("relatorio-pid-e-uid", proof.find(want) != std::string::npos &&
                                         proof.find("uid: " + std::to_string(long(getuid())) + "\n") != std::string::npos);
        check("relatorio-home-e-status", proof.find("HOME: " + home + "\n") != std::string::npos && proof.find("NoNewPrivs:") != std::string::npos &&
                                             proof.find("CapEff:") != std::string::npos && proof.find("SigBlk:") != std::string::npos &&
                                             proof.find("cgroup: ") != std::string::npos && proof.find("fds: ") != std::string::npos);
        check("relatorio-chamadas-do-sistema", proof.find("caps-sys: eff=") != std::string::npos && proof.find("nnp-sys: ") != std::string::npos &&
                                                   proof.find("grupos-sys: ") != std::string::npos);
        check("relatorio-seccomp", proof.find("seccomp-sys: ") != std::string::npos && proof.find("seccomp-ptrace: ") != std::string::npos);
        check("relatorio-testes-do-landlock", proof.find("landlock-le-etc-services: ") != std::string::npos &&
                                                  proof.find("landlock-le-proc: ") != std::string::npos &&
                                                  proof.find("landlock-le-dev-null: ") != std::string::npos &&
                                                  proof.find("landlock-escreve-nos-proprios-dados: ok\n") != std::string::npos &&
                                                  proof.find("landlock-escreve-fora: ") != std::string::npos &&
                                                  proof.find("landlock-lista-dados-do-sistema: ") != std::string::npos);
        check("relatorio-sem-arquivo-temporario", access((home + "/proof.tmp").c_str(), F_OK) != 0);
        int st = 0;
        check("app-fica-vivo", waitpid(pid, &st, WNOHANG) == 0);
        if (pid > 1) kill(pid, SIGKILL);
        check("app-morre-com-sigkill", waitpid(pid, &st, 0) == pid && WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);
    }
    {  // sem pasta de dados gravavel: nao cai nem trava
        const pid_t pid = fork();
        if (pid == 0) {
            setenv("HOME", "/nao/existe", 1);
            execl(app.c_str(), app.c_str(), (char*)nullptr);
            _exit(127);
        }
        usleep(300000);
        int st = 0;
        check("app-sem-home-gravavel-fica-vivo", waitpid(pid, &st, WNOHANG) == 0);
        if (pid > 1) kill(pid, SIGKILL);
        waitpid(pid, &st, 0);
    }

    fx_rm_rf(r);
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
