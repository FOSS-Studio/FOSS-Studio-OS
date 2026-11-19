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
};

struct InstallOptions {
    bool downgrade;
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
