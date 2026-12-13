// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// As operacoes de verdade do filho (child.h): chamadas do sistema, cada uma
// conferida. So roda dentro do processo filho, entre o fork e o exec. O que cada
// uma faz no sistema real (uid 1010, cgroup delegado) so se prova no QEMU [?].
#pragma once
#include "child.h"

// true se real, efetivo e salvo sao todos `want`.
bool child_ids_match(uint32_t real, uint32_t eff, uint32_t saved, uint32_t want);

class RealChildOps : public ChildOps {
public:
    // slow_close: so para testes; fecha descritor por descritor em vez de close_range.
    explicit RealChildOps(bool slow_close = false) : slow_close_(slow_close) {}
    int join_cgroup(const char* cgroup_dir) override;
    int drop_groups() override;    // setgroups(0) e confere que ficou sem grupo nenhum
    int set_gid(uint32_t gid) override;  // setresgid e confere com getresgid
    int set_uid(uint32_t uid) override;  // setresuid e confere com getresuid
    // Zera permitted, effective, inheritable e ambient e confere lendo de volta (EPERM se
    // sobrou algo). O bounding set so e esvaziado se o processo ainda tem CAP_SETPCAP; o
    // spawnd nao tem, entao la ele fica como esta e quem fecha a porta e o no_new_privs [?].
    int drop_caps() override;
    int no_new_privs() override;   // prctl e confere com PR_GET_NO_NEW_PRIVS
    int close_fds(int keep_fd) override;
    int stdio_null() override;
    int change_dir(const char* dir) override;
    // Landlock: leitura e execucao em apps/<id>, /lib e /lib64; leitura e escrita em data/<id>
    // e /dev/null; o resto dos arquivos fica negado. Sem Landlock no kernel devolve o errno
    // (ENOSYS ou EOPNOTSUPP): o app nao nasce sem a restricao.
    // Instala o filtro de seccomp.h/seccomp_filter.cpp (precisa de no_new_privs, ja ligado).
    int seccomp() override;
    int landlock(const LaunchPlan& plan) override;
    // So para testes: mais um caminho de leitura e execucao (ate 8). Guarda o ponteiro, que
    // precisa viver ate o landlock(). Falso se a lista encheu.
    bool add_read_dir(const char* dir);
    int exec(const char* path, char* const argv[], char* const envp[]) override;

private:
    bool slow_close_;
    const char* extra_[8] = {};
    int extra_n_ = 0;
};
