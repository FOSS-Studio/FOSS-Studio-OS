// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Quem mantem os servicos de pe. Nao chama o sistema: o que inicia um servico e o
// relogio entram por parametro, entao o comportamento todo e testavel sem processo
// de verdade. Politica (docs/init.md): so registra no log, nunca reinicia o aparelho;
// um servico que sai e reiniciado quando passam 5 s do INICIO anterior (como o init do
// Android [F, android.googlesource.com/platform/system/core/+/android16-release/init/
// README.md, "restart_period"]), entao um servico que cai na hora tenta de 5 em 5 s e
// um que viveu mais de 5 s volta logo.
#pragma once
#include "start.h"

#include <stdint.h>
#include <sys/types.h>

constexpr int64_t kRestartDelayMs = 5000;  // [P]

class ServiceRunner {
public:
    virtual ~ServiceRunner() {}
    virtual bool exists(const char* exe) = 0;  // existe e e executavel
    virtual StartResult start(const ServiceSpec& spec) = 0;
};

class SvLog {
public:
    virtual ~SvLog() {}
    virtual void line(const char* msg) = 0;
};

enum class SvState : uint8_t {
    Waiting,  // ainda nao iniciado, ou esperando o prazo de reinicio
    Running,
    Skipped,  // o executavel nao existe: fica de fora ate o proximo boot
};

struct SvEntry {
    SvState state;
    pid_t pid;          // quando Running
    int64_t last_start; // ms do ultimo inicio; -1 = nunca
    int64_t due;        // ms em que pode iniciar (Waiting)
    uint32_t starts;    // quantas vezes iniciou com sucesso
};

class Supervisor {
public:
    Supervisor(const ServiceTable& table, ServiceRunner& runner, SvLog& log);

    // Inicia o que ja pode iniciar (todos na primeira vez, na ordem da tabela).
    void tick(int64_t now_ms);
    // Um filho acabou (status de waitpid). false = nao e um servico nosso (orfao).
    bool on_exit(pid_t pid, int status, int64_t now_ms);
    // Ms ate o proximo inicio previsto; -1 se nada espera.
    int64_t next_due_ms(int64_t now_ms) const;
    size_t running() const;
    const SvEntry& entry(size_t i) const { return e_[i]; }
    size_t size() const { return table_.n; }

private:
    ServiceTable table_;
    SvEntry e_[kSvcMax];
    ServiceRunner& runner_;
    SvLog& log_;
    bool first_ = true;
};
