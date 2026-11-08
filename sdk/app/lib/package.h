// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Leitor do pacote .app (docs/formato-app.md, rascunho 0.3).
#pragma once
#include "manifest.h"

constexpr uint64_t kHeaderSize = 64;
constexpr uint64_t kFooterSize = 64;
constexpr uint64_t kSigBlockSize = 96;
constexpr uint64_t kMaxPackageBytes = 2ull << 30;  // 2 GiB
constexpr uint32_t kMaxFiles = 4096;
constexpr uint32_t kMaxChunks = 65536;
constexpr uint32_t kMaxNameBlock = 256 * 1024;
constexpr uint32_t kChunkSize = 65536;
constexpr uint64_t kMaxFileBytes = 1ull << 30;  // 1 GiB
// 16 (cabecalho do indice) + 48 por arquivo + 48 por chunk + nomes
constexpr uint32_t kMaxIndexBytes = 16 + 48 * kMaxFiles + 48 * kMaxChunks + kMaxNameBlock;
// cabecalho + 1 byte de manifesto + indice minimo + assinatura + rodape
constexpr uint64_t kMinPackageBytes = 64 + 1 + 16 + 96 + 64;

enum class PkgError : uint8_t {
    Ok = 0,
    // estrutura
    TooLarge, BadMagic, BadVersion, BadFlags, BadReserved, Truncated,
    BadOffset, LimitExceeded, ReadFailed,
    // manifesto
    BadManifest,
    // indice
    BadName, NamesNotSorted, DuplicateName, DirNotEmpty, BadChunkRun,
    BadFileSize, BadMode, BadChunkSize,
    // cruzado com o manifesto
    MissingExecutable, ExecutableNotRunnable, MissingIcon,
    // assinatura
    BadSignature,
    // chunks
    ChunkDecompressFailed, ChunkSizeMismatch, ChunkHashMismatch,
};

enum class PkgRegion : uint8_t { Footer, Header, Manifest, Index, Signature, Chunk };

struct PackageError {
    PkgError code;
    PkgRegion region;
    uint32_t index;       // arquivo ou chunk que falhou; 0 se nao se aplica
    char detail[64];
    ParseError manifest;  // preenchido so em BadManifest
};

// Fonte de bytes por posicao (pread em producao, memoria nos testes).
struct Source {
    bool (*read)(void* ctx, uint64_t offset, void* buf, size_t n);
    void* ctx;
    uint64_t size;  // tamanho total do pacote
};

// Onde fica cada regiao, ja conferido contra o tamanho real do arquivo.
struct PackageLayout {
    uint64_t file_size;
    uint64_t manifest_off;  // sempre 64
    uint32_t manifest_size;
    uint64_t index_off;
    uint32_t index_size;
    uint64_t data_off;
    uint64_t data_size;
    uint64_t sig_off;
};

// Etapa 1 da verificacao: rodape, depois cabecalho, depois limites.
// Le so 64 + 64 bytes. true com *out preenchido, ou false com *err.
bool read_layout(const Source& src, PackageLayout* out, PackageError* err);
