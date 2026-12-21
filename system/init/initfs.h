// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// As poucas operacoes de arquivo que o init faz fora do exec: ler, escrever (nunca criar),
// mkdir e chown. Uma interface para os testes trocarem por um falso. Cada funcao devolve 0
// ou um errno.
#pragma once
#include <stddef.h>
#include <sys/types.h>

class InitFs {
public:
    virtual ~InitFs() {}
    // Le ate cap-1 bytes e termina com 0; *n = bytes lidos.
    virtual int read_file(const char* path, char* buf, size_t cap, size_t* n) = 0;
    // Uma unica write(2) com o texto inteiro, sem O_CREAT: o arquivo tem que existir (os do
    // cgroup o kernel cria). Cgroup pede escrita de uma vez so.
    virtual int write_file(const char* path, const char* text) = 0;
    virtual int make_dir(const char* path, mode_t mode) = 0;  // EEXIST: ja existe
    virtual int change_owner(const char* path, uid_t uid, gid_t gid) = 0;  // sem seguir link
    // Passa o dono de path e de tudo que esta dentro (sem seguir link), MAS so se path ainda nao for
    // do uid: pasta que ja e do servico nao e percorrida de novo a cada boot. 0 ou um errno.
    virtual int change_owner_tree(const char* path, uid_t uid, gid_t gid) = 0;
};

class RealInitFs : public InitFs {
public:
    int read_file(const char* path, char* buf, size_t cap, size_t* n) override;
    int write_file(const char* path, const char* text) override;
    int make_dir(const char* path, mode_t mode) override;
    int change_owner(const char* path, uid_t uid, gid_t gid) override;
    int change_owner_tree(const char* path, uid_t uid, gid_t gid) override;
};
