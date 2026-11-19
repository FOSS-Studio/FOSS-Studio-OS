// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Registro de apps instalados (<root>/data/system). Um arquivo por app,
// gravado de forma atomica; next-uid so sobe; uma trava para quem escreve.
#pragma once
#include <stddef.h>
#include <stdint.h>

constexpr uint32_t kFirstUid = 10000;
constexpr uint32_t kLastUid = 19999;

enum class AppState : uint8_t { Installed, Removed };

struct AppRecord {
    uint32_t uid;
    uint32_t version[3];
    char key_hex[65];  // chave publica fixada, 64 caracteres minusculos
    AppState state;
};

enum class RegError : uint8_t {
    Ok = 0,
    NotFound,    // nao existe registro (so em reg_read_app)
    Corrupt,     // existe, mas nao esta na forma canonica
    BadArg,      // id ou registro fora das regras
    NoUids,      // acabaram os uids (passou de 19999)
    Busy,        // outra instalacao segura a trava
    IoError,
};

// Cria <root>/data/system/{packages,staging} se faltarem.
RegError reg_init(const char* root);

RegError reg_read_app(const char* root, const char* id, AppRecord* out);
// Grava de forma atomica (temporario, fsync, rename, fsync da pasta).
RegError reg_write_app(const char* root, const char* id, const AppRecord& rec);
// Apaga o registro (remove sem manter dados). Ok tambem se nao existia.
RegError reg_delete_app(const char* root, const char* id);

// Reserva e devolve o proximo uid; next-uid so sobe.
RegError reg_reserve_uid(const char* root, uint32_t* uid);

// Trava exclusiva de <root>/data/system/lock. Devolve o descritor em *fd;
// soltar com reg_unlock.
RegError reg_lock(const char* root, int* fd);
void reg_unlock(int fd);

// Mesma regra do id do manifesto: 2+ partes a-z0-9_, 3 a 64 bytes.
bool reg_valid_id(const char* id);
