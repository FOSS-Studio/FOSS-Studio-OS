// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O disco de dados (FSOS-008, CTX/SPECS/userdata.md): um segundo virtio-blk com serial "fsdata". Em branco e
// formatado; com erro nunca e apagado, e /data vira uma pasta temporaria marcada, para o installd recusar.
// A logica recebe as operacoes perigosas (montar, formatar) por uma interface, para os testes.
#pragma once
#include "supervisor.h"

#include <stddef.h>

constexpr char kDataSerial[] = "fsdata";
constexpr char kDataErrorMark[] = "/data/.disk-error";

// Caminhos /dev/vdX. system: o primeiro disco sem o serial de dados (vazio = nenhum); data: o de dados.
struct Disks {
    char system[32];
    char data[32];
};
void disks_find(const char* sysblock, Disks* out);

// Em branco: primeiro 1 MiB zerado e sem superbloco reserva ext (blocos de 4 KiB 32768, 98304, 163840,
// 229376 e 294912). false = nao deu para ler (nesse caso nao se sabe, e nao se formata).
bool disk_blank(int fd, bool* blank);

class DataOps {
public:
    virtual ~DataOps() {}
    virtual bool blank(const char* dev, bool* out) = 0;
    virtual bool format(const char* dev) = 0;
    virtual int mount_disk(const char* dev) = 0;  // em /data; 0 ou errno
    virtual bool mount_broken() = 0;             // tmpfs marcado em /data
};

enum class DataState {
    None,     // sem disco de dados: /data continua no disco do sistema
    Mounted,
    Broken,
};
DataState data_setup(DataOps& ops, const Disks& disks, SvLog& log);

class RealDataOps : public DataOps {
public:
    bool blank(const char* dev, bool* out) override;
    bool format(const char* dev) override;
    int mount_disk(const char* dev) override;
    bool mount_broken() override;
};

// Cria <root>/data/<id> (0700, do uid do app) para cada app do sistema instalado em <root>/system. Um disco
// novo nao as tem. Devolve quantas falharam.
int data_seed_system_apps(const char* root, bool do_chown, SvLog& log);
