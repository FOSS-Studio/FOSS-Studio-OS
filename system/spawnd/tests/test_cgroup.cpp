// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Cgroup do app (cgroup.h). Os arquivos de limite sao arquivos comuns numa pasta de
// teste; a criacao, o cgroup.kill e a remocao tambem rodam num cgroup v2 de verdade
// quando ha um com permissao (root); senao sao pulados.
#include "cgroup.h"

#include <errno.h>
#include <fcntl.h>
#include <ftw.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static const uint64_t MiB = uint64_t(1) << 20;

static std::string slurp(const std::string& path) {
    std::string out;
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return "<sem arquivo>";
    char b[128];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) out.append(b, n);
    fclose(f);
    return out;
}
static bool put(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "w");
    if (!f) return false;
    const bool ok = fputs(text, f) >= 0;
    return fclose(f) == 0 && ok;
}
static bool exists(const std::string& p) {
    struct stat st;
    return lstat(p.c_str(), &st) == 0;
}
static int rm_cb(const char* p, const struct stat*, int, struct FTW*) { return remove(p); }
static void rm_rf(const char* p) { nftw(p, rm_cb, 16, FTW_DEPTH | FTW_PHYS); }

static const char* kFiles[] = {"memory.max", "memory.high", "cpu.weight", "pids.max", "cgroup.kill"};
static void make_files(const std::string& dir, const char* initial = "") {
    for (const char* f : kFiles) put(dir + "/" + f, initial);
}

int main() {
    umask(0);  // o modo da pasta e o que cg_mkdir pede, sem desconto do umask
    alarm(120);  // trava de seguranca: o teste inteiro nunca passa de 2 minutos
    char tpl[256];
    const char* td = getenv("TMPDIR");
    snprintf(tpl, sizeof tpl, "%s/fso-cg-XXXXXX", td && *td ? td : "/tmp");
    char* tmp = mkdtemp(tpl);
    check("tmpdir", tmp != nullptr);
    if (!tmp) return 1;
    const std::string T = tmp;

    AppLimits fg, bg;
    check("limites-8GiB-primeiro-plano", app_limits(8192 * MiB, kSpForeground, &fg));
    check("limites-8GiB-segundo-plano", app_limits(8192 * MiB, kSpBackground, &bg));

    // caminhos recusados: nada e feito
    {
        const char* bad[] = {"", "/", "relativo/x", "/a//b", "/a/./b", "/a/../b", "/a/", "/a/b/"};
        bool all = true;
        for (const char* d : bad)
            all = all && cg_mkdir(d) == EINVAL && cg_write_limits(d, fg) == EINVAL && cg_create(d, fg) == EINVAL &&
                  cg_set_state(d, 8192 * MiB, 0) == EINVAL && cg_kill(d) == EINVAL && cg_remove(d) == EINVAL;
        check("caminho-ruim-recusado-em-tudo", all);
        check("caminho-nulo-recusado", cg_mkdir(nullptr) == EINVAL && cg_kill(nullptr) == EINVAL &&
                                            cg_remove(nullptr) == EINVAL && cg_create(nullptr, fg) == EINVAL);
        check("caminho-longo-demais", cg_kill(("/" + std::string(2000, 'a')).c_str()) == EINVAL);
    }

    // cg_mkdir
    {
        const std::string d = T + "/app-10000";
        check("mkdir-cria", cg_mkdir(d.c_str()) == 0 && exists(d));
        struct stat st;
        check("mkdir-modo-0755", stat(d.c_str(), &st) == 0 && (st.st_mode & 0777) == 0755);
        check("mkdir-existente-EEXIST", cg_mkdir(d.c_str()) == EEXIST);
        check("mkdir-pai-nao-existe", cg_mkdir((T + "/nao/app-1").c_str()) == ENOENT);
    }

    // cg_write_limits: valores certos, nesta ordem, so nos arquivos que existem
    {
        const std::string d = T + "/w1";
        mkdir(d.c_str(), 0755);
        make_files(d, "lixo-antigo-bem-comprido");
        check("write-limites-ok", cg_write_limits(d.c_str(), fg) == 0);
        check("write-memory.max", slurp(d + "/memory.max") == std::to_string(fg.mem_max));
        check("write-memory.high", slurp(d + "/memory.high") == std::to_string(fg.mem_high));
        check("write-cpu.weight", slurp(d + "/cpu.weight") == "100");
        check("write-pids.max", slurp(d + "/pids.max") == "4096");
        check("write-8GiB-max-5120MiB", fg.mem_max == 5120 * MiB && slurp(d + "/memory.max") == "5368709120");
        check("write-nao-toca-cgroup.kill", slurp(d + "/cgroup.kill") == "lixo-antigo-bem-comprido");
        check("write-nao-cria-arquivo", !exists(d + "/nofile") && !exists(d + "/cgroup.procs"));
    }
    {
        const std::string d = T + "/w2";  // falta arquivo de controlador: ENOENT, para no primeiro erro
        mkdir(d.c_str(), 0755);
        put(d + "/memory.max", "");
        check("write-falta-memory.high", cg_write_limits(d.c_str(), fg) == ENOENT);
        check("write-escreveu-o-primeiro", slurp(d + "/memory.max") == std::to_string(fg.mem_max));
        check("write-nao-criou-o-que-faltava", !exists(d + "/memory.high") && !exists(d + "/cpu.weight"));
    }
    {
        const std::string d = T + "/w3";  // arquivo que e pasta: EISDIR no meio, o resto nao e escrito
        mkdir(d.c_str(), 0755);
        put(d + "/memory.max", "");
        mkdir((d + "/memory.high").c_str(), 0755);
        put(d + "/cpu.weight", "x");
        check("write-erro-no-meio-EISDIR", cg_write_limits(d.c_str(), fg) == EISDIR);
        check("write-parou-no-erro", slurp(d + "/cpu.weight") == "x");
    }
    {
        check("write-pasta-nao-existe", cg_write_limits((T + "/nada").c_str(), fg) == ENOENT);
    }

    // cg_create: mkdir + limites; sem os arquivos do kernel desfaz a pasta
    {
        const std::string d = T + "/c1";
        check("create-sem-arquivos-falha", cg_create(d.c_str(), fg) == ENOENT);
        check("create-desfez-a-pasta", !exists(d));
        const std::string e = T + "/c2";
        mkdir(e.c_str(), 0755);
        put(e + "/guardado", "meu");
        check("create-ja-existe-EEXIST", cg_create(e.c_str(), fg) == EEXIST);
        check("create-nao-apagou-a-existente", exists(e) && slurp(e + "/guardado") == "meu");
    }

    // cg_set_state: so memory.high e cpu.weight; memory.max nao muda
    {
        const std::string d = T + "/s1";
        mkdir(d.c_str(), 0755);
        make_files(d, "x");
        check("state-segundo-plano", cg_set_state(d.c_str(), 8192 * MiB, kSpBackground) == 0);
        check("state-bg-memory.high", slurp(d + "/memory.high") == std::to_string(bg.mem_high));
        check("state-bg-cpu.weight", slurp(d + "/cpu.weight") == "20");
        check("state-nao-mexe-em-memory.max-nem-pids", slurp(d + "/memory.max") == "x" && slurp(d + "/pids.max") == "x");
        check("state-primeiro-plano", cg_set_state(d.c_str(), 8192 * MiB, kSpForeground) == 0);
        check("state-fg-memory.high", slurp(d + "/memory.high") == std::to_string(fg.mem_high));
        check("state-fg-cpu.weight", slurp(d + "/cpu.weight") == "100");
        check("state-bg-menor-que-fg", bg.mem_high < fg.mem_high && bg.cpu_weight < fg.cpu_weight);
        check("state-bg-igual-max", bg.mem_max == fg.mem_max);
        put(d + "/memory.high", "antes");
        put(d + "/cpu.weight", "antes");
        check("state-invalido-EINVAL", cg_set_state(d.c_str(), 8192 * MiB, 2) == EINVAL);
        check("state-memtotal-pequeno-EINVAL", cg_set_state(d.c_str(), 1 * MiB, 0) == EINVAL);
        check("state-memtotal-zero-EINVAL", cg_set_state(d.c_str(), 0, 0) == EINVAL);
        check("state-invalido-nao-escreveu", slurp(d + "/memory.high") == "antes" && slurp(d + "/cpu.weight") == "antes");
        check("state-pasta-nao-existe", cg_set_state((T + "/nada").c_str(), 8192 * MiB, 0) == ENOENT);
    }

    // cg_kill e cg_remove em pasta comum
    {
        const std::string d = T + "/k1";
        mkdir(d.c_str(), 0755);
        check("kill-sem-arquivo-ENOENT", cg_kill(d.c_str()) == ENOENT);
        put(d + "/cgroup.kill", "");
        check("kill-escreve-1", cg_kill(d.c_str()) == 0 && slurp(d + "/cgroup.kill") == "1");
        check("remove-pasta-cheia-recusada", cg_remove(d.c_str()) == ENOTEMPTY);
        unlink((d + "/cgroup.kill").c_str());
        check("remove-ok", cg_remove(d.c_str()) == 0 && !exists(d));
        check("remove-nao-existe-ENOENT", cg_remove(d.c_str()) == ENOENT);
    }

    // cgroup v2 de verdade, se houver um onde da para criar pasta
    bool ran = false;
    {
        const char* roots[] = {"/sys/fs/cgroup", "/sys/fs/cgroup/unified"};
        for (const char* r : roots) {
            const std::string probe = std::string(r) + "/cgroup.procs";
            const std::string d = std::string(r) + "/fso-test-" + std::to_string(getpid());
            if (access(probe.c_str(), W_OK) != 0 || mkdir(d.c_str(), 0755) != 0) continue;
            rmdir(d.c_str());
            ran = true;
            printf("# cgroup v2 de verdade em %s\n", r);

            check("real-mkdir", cg_mkdir(d.c_str()) == 0 && exists(d + "/cgroup.procs") && exists(d + "/cgroup.kill"));
            check("real-mkdir-EEXIST", cg_mkdir(d.c_str()) == EEXIST);
            check("real-remove-vazio", cg_remove(d.c_str()) == 0 && !exists(d));

            // cg_create: com ou sem controladores ligados, nunca sobra pasta de app sem limite
            const int ce = cg_create(d.c_str(), fg);
            check("real-create-ok-ou-desfeito", (ce == 0 && exists(d)) || (ce != 0 && !exists(d)));
            if (ce == 0) {
                check("real-create-memory.max-lido-de-volta", slurp(d + "/memory.max").find(std::to_string(fg.mem_max)) == 0);
                cg_remove(d.c_str());
            }
            printf("# cg_create devolveu %d (ENOENT = controlador nao ligado nesta raiz)\n", ce);

            // cg_kill de verdade: um filho dorme dentro do cgroup e morre por SIGKILL
            if (cg_mkdir(d.c_str()) == 0) {
                fflush(stdout);
                const pid_t p = fork();
                if (p == 0) {
                    const std::string procs = d + "/cgroup.procs";
                    const int fd = open(procs.c_str(), O_WRONLY);
                    char b[24];
                    const int n = snprintf(b, sizeof b, "%d", int(getpid()));
                    if (fd < 0 || write(fd, b, size_t(n)) != n) _exit(90);
                    close(fd);
                    for (;;) pause();
                }
                // espera o filho entrar no cgroup
                bool in = false;
                for (int i = 0; i < 200 && !in; i++) {
                    in = slurp(d + "/cgroup.procs").find(std::to_string(p)) != std::string::npos;
                    if (!in) usleep(10000);
                }
                check("real-kill-filho-entrou-no-cgroup", in);
                check("real-remove-com-processo-EBUSY", cg_remove(d.c_str()) == EBUSY);
                check("real-kill-escreveu", cg_kill(d.c_str()) == 0);
                int st = 0;
                pid_t w = 0;
                for (int i = 0; i < 300 && w == 0; i++) {  // ate 3 s; o teste nunca fica esperando para sempre
                    w = waitpid(p, &st, WNOHANG);
                    if (w == 0) usleep(10000);
                }
                if (w == 0) {  // o cg_kill nao matou: mata na mao e recolhe
                    kill(p, SIGKILL);
                    waitpid(p, &st, 0);
                    w = -1;
                }
                check("real-kill-matou-com-SIGKILL", w == p && WIFSIGNALED(st) && WTERMSIG(st) == SIGKILL);
                int e = EBUSY;
                for (int i = 0; i < 200 && e == EBUSY; i++) {
                    e = cg_remove(d.c_str());
                    if (e == EBUSY) usleep(10000);
                }
                check("real-remove-depois-da-morte", e == 0 && !exists(d));
                if (e != 0) kill(p, SIGKILL);
            }
            break;
        }
    }
    if (!ran) printf("pulado: cgroup v2 de verdade (precisa de root e de um cgroup v2 montado)\n");

    rm_rf(tmp);
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
