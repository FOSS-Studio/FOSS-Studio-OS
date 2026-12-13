// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Passo a passo do filho do spawnd, entre o fork e o exec (docs/appsd.md, "Criacao do
// processo do app"). Aqui so a ORDEM e o aviso ao pai; cada passo de verdade
// (setuid, cgroup, close_range...) fica atras de ChildOps. Assim a ordem se testa em
// qualquer Linux e as chamadas reais entram nas partes seguintes.
#pragma once
#include "launch.h"

// Os passos, na ordem em que rodam. O numero vai no aviso ao pai.
enum class ChildStep : uint8_t {
    Args = 0,  // argumentos ruins; nenhum passo rodou
    JoinCgroup = 1,  // ainda como uid do spawnd: so ele pode escrever no cgroup
    DropGroups = 2,  // sem grupos suplementares
    SetGid = 3,      // gid antes do uid: depois do setuid nao ha mais permissao
    SetUid = 4,
    DropCaps = 5,    // sem permissao especial nenhuma (capabilities); depois do uid, que ainda precisa delas
    NoNewPrivs = 6,
    CloseFds = 7,    // tudo de 3 em diante, menos o cano de aviso
    StdioNull = 8,   // 0, 1 e 2 apontam para /dev/null
    ChangeDir = 9,   // pasta de trabalho = HOME do app
    Exec = 10,
    Seccomp = 12,    // filtro de chamadas do sistema; por ultimo de todos, depois do Landlock
    Landlock = 11,   // restringe os arquivos que o app enxerga; roda por ultimo, logo antes do Exec (o numero so identifica o passo)
};
constexpr uint32_t kChildStepFirst = 1;
constexpr uint32_t kChildStepLast = 12;

// Cada operacao devolve 0 se deu certo ou um errno (> 0). Producao: chamadas do
// sistema; testes: um falso que anota a ordem.
class ChildOps {
public:
    virtual ~ChildOps() {}
    virtual int join_cgroup(const char* cgroup_dir) = 0;  // escreve o pid em <dir>/cgroup.procs
    virtual int drop_groups() = 0;                        // setgroups(0)
    virtual int set_gid(uint32_t gid) = 0;                // real, efetivo e salvo
    virtual int set_uid(uint32_t uid) = 0;                // real, efetivo e salvo
    virtual int drop_caps() = 0;                          // zera as capabilities e confere
    virtual int no_new_privs() = 0;
    virtual int close_fds(int keep_fd) = 0;               // fecha de 3 em diante, menos keep_fd
    virtual int stdio_null() = 0;
    virtual int change_dir(const char* dir) = 0;
    virtual int seccomp() = 0;                             // so as chamadas da lista fixa; a outra mata o app
    virtual int landlock(const LaunchPlan& plan) = 0;     // so enxerga o que a lista fixa do spawnd permite
    // So volta se falhar; o falso dos testes pode devolver 0 (= "o exec aconteceu").
    virtual int exec(const char* path, char* const argv[], char* const envp[]) = 0;
};

struct ChildResult {
    bool ok;         // todos os passos deram certo (so no falso: o exec real nao volta)
    ChildStep step;  // passo que falhou (Args se os argumentos eram ruins)
    int err;         // errno do passo
};

// Roda os passos na ordem e para no primeiro erro, sem rodar os seguintes. Em erro
// escreve o aviso (8 bytes, abaixo) em report_fd, que precisa ser >= 3 e CLOEXEC; no
// exec bem-sucedido o cano fecha sozinho e o pai le "fim". Depois de um erro quem
// chamou faz _exit sem rodar mais nada. Se nem o aviso couber, o pai ve o fim do cano
// como se fosse exec: nesse caso o EXITED chega logo em seguida.
ChildResult child_run(ChildOps& ops, const LaunchPlan& plan, int report_fd);

// Aviso do filho ao pai: 8 bytes = passo (u32 little-endian) + errno (u32 little-endian).
constexpr size_t kChildReportSize = 8;
void child_report_encode(ChildStep step, int err, uint8_t out[kChildReportSize]);

enum class ReportKind : uint8_t {
    ExecOk,   // o cano fechou sem nada: o exec aconteceu
    Failed,   // *step e *err dizem onde parou
    Garbled,  // tamanho ou valores fora das regras: conta como falha
    IoError,  // read falhou
};
// Decide o que significam n bytes lidos do cano (0 = fim).
ReportKind child_report_decode(const uint8_t* buf, size_t n, ChildStep* step, int* err);

// Le o cano do filho ate o fim ou ate 8 bytes e decide. Bloqueia: o filho acaba o
// exec (ou falha) em instantes, mas quem chama decide se poe prazo.
ReportKind child_read_report(int fd, ChildStep* step, int* err);
