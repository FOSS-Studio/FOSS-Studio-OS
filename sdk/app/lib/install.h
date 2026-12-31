// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Instalacao do .app (modelo transacional): verifica, extrai para staging,
// confere, e so entao move e grava o registro. Sem popup, permissoes nem chown.
#pragma once
#include "package.h"

enum class InstallError : uint8_t {
    Ok = 0,
    Busy,               // outra instalacao segura a trava
    BadPackage,         // verify_package recusou
    KeyMismatch,        // chave diferente da fixada
    AlreadyInstalled,   // mesma versao
    DowngradeNeedsFlag, // versao menor sem --downgrade
    PinBlocked,         // --downgrade com PIN definido (verificador ainda nao existe)
    NoUids,
    ExtractFailed,      // extracao ou releitura falhou
    RegistryFailed,
    Io,
    SystemApp,          // o id e de um app do sistema (so muda com o OS)
};

// Ganchos opcionais de quem instala (o installd). Tudo zerado = comportamento de linha de comando.
struct InstallOptions {
    bool downgrade;
    // Quem descomprime os chunks; nullptr = o zstd deste processo. O installd passa um que fala com o
    // filho sem privilegio. O que ele devolve e conferido contra o indice assinado de qualquer jeito.
    const FrameDecoder* decoder;
    // Chamado depois de extrair e conferir, com o uid ja decidido e ANTES de gravar o registro (o
    // registro e o ponto em que o app existe). Cria/ajusta a pasta de dados data/<id> (o installd
    // faz o chown para o uid do app). Pode ser chamado de novo numa atualizacao: tem de ser idempotente.
    // false = a instalacao e desfeita e o resultado e Io. nullptr = nao faz nada.
    bool (*prepare_data)(void* ctx, const char* root, const char* id, uint32_t uid);
    void* prepare_ctx;
};

struct InstallResult {
    InstallError code;
    char msg[240];
    uint32_t uid;
    bool updated;       // true se havia versao instalada antes
    PackageError pkg;   // preenchido em BadPackage e em falhas de chunk
};

bool install_package(const char* root, const Source& src, const InstallOptions& opt,
                     InstallResult* r);
bool install_file(const char* root, const char* pkg_path, const InstallOptions& opt,
                  InstallResult* r);

// Apaga sobras (staging e versoes que o registro nao aponta) e conserta o
// link current. Pega a trava; false se ocupada.
bool install_cleanup(const char* root);

// Existe <root>/data/system/pin?
bool pin_is_set(const char* root);
