// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Manifesto do .app (docs/manifesto.md, rascunho 0.2).
// Todos os textos sao copias terminadas em zero: o Manifest nao depende
// do buffer de onde foi lido.
#pragma once
#include <stddef.h>
#include <stdint.h>

enum class Category : uint8_t { Games, Tools, Media, Communication, Productivity, Other };

enum class License : uint8_t {
    Bsd0, Agpl3Only, Agpl3OrLater, Apache2, Bsd2, Bsd3, Cc0,
    Gpl2Only, Gpl2OrLater, Gpl3Only, Gpl3OrLater, Isc,
    Lgpl21Only, Lgpl21OrLater, Lgpl3Only, Lgpl3OrLater,
    Mit, Mpl2, Unlicense, Proprietary
};

// Permissoes: um bit cada, na ordem canonica do manifesto.
enum Permission : uint16_t {
    PermNetwork        = 1 << 0,
    PermFilesImages    = 1 << 1,
    PermFilesVideos    = 1 << 2,
    PermFilesAudio     = 1 << 3,
    PermFilesDocuments = 1 << 4,
    PermFilesDownloads = 1 << 5,
    PermNotifications  = 1 << 6,
    PermBackgroundAudio    = 1 << 7,
    PermBackgroundTransfer = 1 << 8,
    PermFilesAll       = 1 << 9,
    PermInstall        = 1 << 10,
};

enum class ActionKind : uint8_t { Home, Open, Send };

constexpr size_t kMaxManifestBytes = 16 * 1024;
constexpr size_t kMaxId = 64;
constexpr size_t kMaxName = 128;     // 32 caracteres UTF-8, ate 4 bytes cada
constexpr size_t kMaxPath = 128;
constexpr size_t kMaxLangs = 16;
constexpr size_t kLangTag = 5;       // "pt-BR"
constexpr size_t kMaxTypes = 32;
constexpr size_t kMaxMime = 64;
constexpr size_t kMaxActions = 3;
constexpr uint32_t kMaxVersionPart = 2026810;

struct LocalName {
    char lang[kLangTag + 1];
    char name[kMaxName + 1];
};

struct Action {
    bool present;                    // o app atende esta acao
    uint8_t type_count;              // sempre 0 em Home
    char types[kMaxTypes][kMaxMime + 1];
};

struct Manifest {
    uint32_t format;
    char id[kMaxId + 1];
    char name[kMaxName + 1];
    uint32_t version[3];             // maior, menor, correcao
    // architecture e type: o leitor so aceita "aarch64" e "app", nao guarda
    uint32_t api_min;
    uint32_t api_target;
    Category category;
    char executable[kMaxPath + 1];
    bool has_icon;
    char icon[kMaxPath + 1];
    License license;
    uint8_t name_count;
    LocalName names[kMaxLangs];
    uint16_t permissions;            // bits de Permission
    Action actions[kMaxActions];     // indexado por ActionKind
};

enum class ErrorCode : uint8_t {
    Ok = 0,
    TooLarge,          // mais de 16 KiB
    BadEncoding,       // nao e UTF-8 valido
    BadLineEnding,     // \r, ou falta \n no fim
    BadWhitespace,     // espaco sobrando, linha em branco fora do lugar
    BadSyntax,         // linha que nao e chave = valor, secao ou item
    KeyOutOfOrder,
    UnknownKey,
    DuplicateKey,
    MissingKey,
    BadValue,          // valor invalido para a chave (detail diz qual)
    ValueTooLong,
    BadId,
    BadVersion,
    BadPath,
    BadName,
    BadLanguage,
    UnknownCategory,
    UnknownLicense,
    UnknownPermission,
    DuplicatePermission,
    PermissionOutOfOrder,
    UnknownAction,
    ActionOutOfOrder,
    BadMime,
    MimeNotSorted,
    MimeRedundant,
    TooManyItems,
    ApiTargetBelowMin,
    SectionOutOfOrder,
};

struct ParseError {
    ErrorCode code;
    uint32_t line;       // 1 a N; 0 se o erro nao e de uma linha
    char detail[64];     // trecho curto, ex. o nome da chave
};

// Le e confere o manifesto. Devolve true e preenche *out, ou false e
// preenche *err. Em caso de erro o conteudo de *out e indefinido.
bool parse_manifest(const uint8_t* data, size_t size, Manifest* out, ParseError* err);
