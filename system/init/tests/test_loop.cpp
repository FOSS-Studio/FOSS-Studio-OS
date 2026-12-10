// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Supervisor + RealRunner com processos de verdade e relogio falso: o que o laco do init
// faz, sem esperar 5 s de verdade. O proprio binario, copiado, e o servico (--exit N).
#include "boot.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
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
    bool has(const char* part) const {
        for (auto& l : lines)
            if (l.find(part) != std::string::npos) return true;
        return false;
    }
};
static std::string slurp(const char* p) {
    std::string s;
    if (FILE* f = fopen(p, "r")) {
        char b[4096];
        size_t n;
        while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
        fclose(f);
    }
    return s;
}
static void reap(Supervisor& sv, int64_t now, pid_t want) {
    int st = 0;
    const pid_t p = waitpid(want, &st, 0);
    if (p > 0) sv.on_exit(p, st, now);
}

int main(int argc, char** argv) {
    if (argc >= 3 && !strcmp(argv[1], "--exit")) return atoi(argv[2]);

    const char* t = getenv("TMPDIR");
    const std::string dir = std::string(t && t[0] ? t : "/tmp") + "/fso-loop-" + std::to_string(int(getpid()));
    if (mkdir(dir.c_str(), 0755) != 0) {
        printf("FALHOU pasta-temporaria\n");
        return 1;
    }
    const std::string exe = dir + "/svc";
    {
        const std::string self = slurp("/proc/self/exe");
        FILE* f = fopen(exe.c_str(), "w");
        if (!f) {
            printf("FALHOU copia\n");
            return 1;
        }
        fwrite(self.data(), 1, self.size(), f);
        fclose(f);
        chmod(exe.c_str(), 0755);
    }
    ServiceTable tab;
    memset(&tab, 0, sizeof tab);
    ServiceSpec& a = tab.s[tab.n++];
    snprintf(a.name, sizeof a.name, "a");
    a.root = true;
    snprintf(a.argv[0], sizeof a.argv[0], "%s", exe.c_str());
    snprintf(a.argv[1], sizeof a.argv[1], "--exit");
    snprintf(a.argv[2], sizeof a.argv[2], "3");
    a.argc = 3;
    ServiceSpec& b = tab.s[tab.n++];
    snprintf(b.name, sizeof b.name, "b");
    b.root = true;
    snprintf(b.argv[0], sizeof b.argv[0], "%s/nao-existe", dir.c_str());
    b.argc = 1;

    RealRunner runner(-1);
    check("runner-existe", runner.exists(exe.c_str()) && !runner.exists(b.argv[0]) && !runner.exists(dir.c_str()));
    {
        const std::string noexec = dir + "/x";
        FILE* f = fopen(noexec.c_str(), "w");
        if (f) fclose(f);
        chmod(noexec.c_str(), 0644);
        check("runner-sem-x-nao-existe", !runner.exists(noexec.c_str()) || geteuid() == 0);
    }
    Log log;
    Supervisor sv(tab, runner, log);
    sv.tick(0);
    check("a-iniciou", sv.entry(0).state == SvState::Running && sv.entry(0).pid > 1);
    check("b-ausente", sv.entry(1).state == SvState::Skipped && log.has("b: pulado"));
    pid_t first = sv.entry(0).pid;
    reap(sv, 1000, first);
    check("saida-3-no-log", log.has("a: saiu com codigo 3"));
    check("espera-ate-5s", sv.entry(0).state == SvState::Waiting && sv.next_due_ms(1000) == 4000);
    sv.tick(4999);
    check("antes-do-prazo", sv.running() == 0);
    sv.tick(5000);
    check("reiniciou-processo-novo", sv.running() == 1 && sv.entry(0).pid != first && sv.entry(0).starts == 2);
    const pid_t second = sv.entry(0).pid;
    kill(second, SIGKILL);
    reap(sv, 9000, second);
    check("sinal-no-log", log.has("a: morto pelo sinal 9") || log.has("a: saiu com codigo 3"));  // pode ter saido antes do kill
    check("sem-processo-sobrando", waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD);

    // executavel que some depois do boot: falha de exec vira "erro ao iniciar" e nova tentativa
    unlink(exe.c_str());
    sv.tick(20000);
    check("exec-sumiu-erro-no-log", log.has("a: erro ao iniciar"));
    check("exec-sumiu-retenta-em-5s", sv.next_due_ms(20000) == 5000 && sv.running() == 0);
    check("exec-sumiu-sem-processo-sobrando", waitpid(-1, nullptr, WNOHANG) == -1 && errno == ECHILD);

    if (system(("rm -rf " + dir).c_str()) != 0) {}
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
