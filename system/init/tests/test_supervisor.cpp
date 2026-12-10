// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "supervisor.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

struct FakeRunner : ServiceRunner {
    std::vector<std::string> missing;
    std::vector<std::string> started;  // nomes, na ordem
    int fail_next = 0;                 // quantos starts seguidos falham
    pid_t next_pid = 100;
    bool exists(const char* exe) override {
        for (const auto& m : missing)
            if (m == exe) return false;
        return true;
    }
    StartResult start(const ServiceSpec& s) override {
        if (fail_next > 0) {
            fail_next--;
            return StartResult{false, -1, StartStep::Exec, ENOENT};
        }
        started.push_back(s.name);
        return StartResult{true, next_pid++, StartStep::None, 0};
    }
};
struct FakeLog : SvLog {
    std::vector<std::string> lines;
    void line(const char* m) override { lines.push_back(m); }
    bool has(const char* part) const {
        for (const auto& l : lines)
            if (l.find(part) != std::string::npos) return true;
        return false;
    }
};

static ServiceTable table(std::initializer_list<const char*> names) {
    ServiceTable t;
    memset(&t, 0, sizeof t);
    for (const char* n : names) {
        ServiceSpec& s = t.s[t.n++];
        snprintf(s.name, sizeof s.name, "%s", n);
        snprintf(s.argv[0], sizeof s.argv[0], "/bin/%s", n);
        s.argc = 1;
        s.uid = s.gid = 1000;
    }
    return t;
}
static int exited(int code) { return code << 8; }  // status de waitpid: saiu com codigo
static int killed(int sig) { return sig; }         // status de waitpid: morto por sinal

int main() {
    {  // primeiro tick: todos, na ordem
        FakeRunner r;
        FakeLog l;
        Supervisor sv(table({"dds", "appsd", "spawnd"}), r, l);
        check("nada-antes-do-tick", sv.running() == 0 && r.started.empty());
        sv.tick(0);
        check("inicia-na-ordem", r.started == std::vector<std::string>({"dds", "appsd", "spawnd"}) && sv.running() == 3);
        check("pids-guardados", sv.entry(0).pid == 100 && sv.entry(2).pid == 102 && sv.entry(1).starts == 1);
        check("log-iniciado", l.has("dds: iniciado (pid 100)"));
        sv.tick(10);
        check("tick-nao-reinicia-quem-roda", r.started.size() == 3);
        check("sem-espera-quando-tudo-roda", sv.next_due_ms(10) == -1);
    }
    {  // executavel que nao existe: pulado para sempre
        FakeRunner r;
        r.missing = {"/bin/appsd"};
        FakeLog l;
        Supervisor sv(table({"dds", "appsd", "spawnd"}), r, l);
        sv.tick(0);
        check("ausente-saltado", r.started == std::vector<std::string>({"dds", "spawnd"}) && sv.entry(1).state == SvState::Skipped);
        check("ausente-no-log", l.has("appsd: pulado"));
        r.missing.clear();
        sv.tick(60000);
        check("ausente-nao-volta", sv.entry(1).state == SvState::Skipped && r.started.size() == 2);
        check("ausente-nao-conta-na-espera", sv.next_due_ms(60000) == -1);
        check("saida-de-ausente-nao-e-nossa", !sv.on_exit(555, exited(0), 1));
    }
    {  // saiu cedo: espera ate inicio + 5 s
        FakeRunner r;
        FakeLog l;
        Supervisor sv(table({"dds"}), r, l);
        sv.tick(1000);
        check("saida-reconhecida", sv.on_exit(100, exited(1), 2000));
        check("saida-no-log", l.has("dds: saiu com codigo 1"));
        check("espera-ate-inicio-mais-5s", sv.entry(0).state == SvState::Waiting && sv.entry(0).due == 6000 && sv.next_due_ms(2000) == 4000);
        sv.tick(5999);
        check("antes-do-prazo-nao-inicia", r.started.size() == 1 && sv.running() == 0);
        sv.tick(6000);
        check("no-prazo-inicia", r.started.size() == 2 && sv.entry(0).pid == 101 && sv.entry(0).starts == 2 && sv.entry(0).last_start == 6000);
    }
    {  // viveu mais de 5 s: volta logo
        FakeRunner r;
        FakeLog l;
        Supervisor sv(table({"dds"}), r, l);
        sv.tick(0);
        sv.on_exit(100, killed(9), 20000);
        check("sinal-no-log", l.has("dds: morto pelo sinal 9"));
        check("viveu-muito-volta-logo", sv.entry(0).due == 20000 && sv.next_due_ms(20000) == 0);
        sv.tick(20000);
        check("reinicia", sv.running() == 1 && r.started.size() == 2);
    }
    {  // falha ao iniciar: tenta de novo em 5 s
        FakeRunner r;
        r.fail_next = 2;
        FakeLog l;
        Supervisor sv(table({"dds", "spawnd"}), r, l);
        sv.tick(0);
        check("falha-nenhum-iniciou", sv.running() == 0 && r.started.empty());
        check("falha-no-log", l.has("dds: erro ao iniciar (passo 15") && l.has("spawnd: erro ao iniciar"));
        check("falha-espera-5s", sv.entry(0).due == 5000 && sv.next_due_ms(0) == 5000);
        sv.tick(4999);
        check("falha-antes-do-prazo", sv.running() == 0);
        sv.tick(5000);
        check("falha-tenta-de-novo", sv.running() == 2 && r.started.size() == 2);
        check("falha-so-existe-na-1a-vez", !l.has("pulado"));
    }
    {  // saidas que nao sao de servico
        FakeRunner r;
        FakeLog l;
        Supervisor sv(table({"dds"}), r, l);
        sv.tick(0);
        check("orfao-ignorado", !sv.on_exit(999, exited(0), 1) && sv.running() == 1);
        check("pid-1-ignorado", !sv.on_exit(1, exited(0), 1) && !sv.on_exit(0, exited(0), 1) && !sv.on_exit(-1, exited(0), 1));
        check("saiu-duas-vezes-so-conta-uma", sv.on_exit(100, exited(0), 1) && !sv.on_exit(100, exited(0), 2));
    }
    {  // varios saem juntos; cada um com seu prazo
        FakeRunner r;
        FakeLog l;
        Supervisor sv(table({"a", "b"}), r, l);
        sv.tick(0);
        sv.tick(0);
        sv.on_exit(100, exited(0), 1000);
        sv.on_exit(101, exited(0), 7000);
        check("prazos-independentes", sv.entry(0).due == 5000 && sv.entry(1).due == 7000);
        check("proximo-e-o-menor", sv.next_due_ms(1000) == 4000);
        sv.tick(5000);
        check("so-o-vencido-reinicia", sv.entry(0).state == SvState::Running && sv.entry(1).state == SvState::Waiting);
    }
    {  // o proximo e o MENOR prazo, mesmo quando o primeiro da tabela tem o maior
        FakeRunner r;
        FakeLog l;
        Supervisor sv(table({"a", "b"}), r, l);
        sv.tick(0);                       // a = 100, b = 101
        sv.on_exit(100, exited(0), 9000);  // a: prazo 9000
        sv.tick(9000);                    // a reinicia (102), last_start 9000
        sv.on_exit(101, exited(0), 9000);  // b: prazo 9000, ainda esperando
        sv.on_exit(102, exited(0), 9100);  // a: prazo 14000
        check("menor-prazo-mesmo-com-o-primeiro-maior", sv.entry(0).due == 14000 && sv.entry(1).due == 9000 && sv.next_due_ms(9100) == 0);
    }
    {  // tabela vazia e cheia
        FakeRunner r;
        FakeLog l;
        Supervisor empty(table({}), r, l);
        empty.tick(0);
        check("vazia", empty.running() == 0 && empty.next_due_ms(0) == -1 && empty.size() == 0);
        ServiceTable t;
        memset(&t, 0, sizeof t);
        for (size_t i = 0; i < kSvcMax; i++) {
            ServiceSpec& s = t.s[t.n++];
            snprintf(s.name, sizeof s.name, "s%zu", i);
            snprintf(s.argv[0], sizeof s.argv[0], "/bin/s%zu", i);
            s.argc = 1;
        }
        Supervisor full(t, r, l);
        full.tick(0);
        check("cheia", full.running() == kSvcMax && r.started.size() == kSvcMax);
    }
    printf(failures ? "%d FALHOU\n" : "0 FALHOU\n", failures);
    return failures ? 1 : 0;
}
