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
    SinkFailed,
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

// ---- Parte 5b: indice ----

enum : uint8_t { kTypeFile = 0, kTypeDir = 1 };

// Indice carregado e ja conferido (canonicidade completa). Os ponteiros
// apontam para dentro de data; liberar com free_index.
struct Index {
    uint8_t* data;
    uint32_t file_count;
    uint32_t chunk_count;
    uint32_t names_size;
    const uint8_t* files;   // 48 bytes por entrada
    const uint8_t* chunks;  // 48 bytes por entrada
    const uint8_t* names;
};

struct FileEntry {
    const uint8_t* name;  // sem terminador
    uint16_t name_len;
    uint8_t type;         // kTypeFile ou kTypeDir
    uint8_t mode;         // 0 = 0644, 1 = 0755
    uint64_t size;
    uint32_t first_chunk;
    uint32_t chunk_count;
};

struct ChunkEntry {
    uint64_t offset;      // dentro da regiao de dados
    uint32_t comp_size;
    uint32_t size;        // descomprimido
    const uint8_t* sha256;  // 32 bytes
};

// Le o indice e confere tudo, sem tocar nos chunks. So aloca depois de
// read_layout ter validado o tamanho. true com *out preenchido (liberar
// com free_index), ou false com *err (e *out zerado).
bool read_index(const Source& src, const PackageLayout& layout, Index* out, PackageError* err);
void free_index(Index* ix);
FileEntry file_entry(const Index& ix, uint32_t i);   // i < file_count
ChunkEntry chunk_entry(const Index& ix, uint32_t k); // k < chunk_count

// ---- Parte 5c1: verificacao (estrutura, manifesto, indice, assinatura) ----

class VerifiedPackage;
// Faz toda a verificacao SEM tocar em nenhum chunk. Devolve nullptr com
// *err preenchido, ou um objeto que so existe se a assinatura confere.
VerifiedPackage* verify_package(const Source& src, PackageError* err);
void free_verified(VerifiedPackage* vp);

struct VerifiedData {
    Manifest manifest;
    Index index;
    PackageLayout layout;
    uint8_t public_key[32];
    uint8_t manifest_raw[kMaxManifestBytes];  // bytes do manifesto; so valem com a assinatura conferida
    Source src;  // ctx precisa viver tanto quanto o VerifiedPackage
};

// Construtor privado: so verify_package cria. A leitura de chunks (5c2)
// vai aceitar apenas este tipo.
class VerifiedPackage {
public:
    const Manifest& manifest() const { return d_.manifest; }
    const Index& index() const { return d_.index; }
    const PackageLayout& layout() const { return d_.layout; }
    const uint8_t* public_key() const { return d_.public_key; }
    // Os bytes exatos do manifesto que a assinatura cobre (layout().manifest_size bytes).
    const uint8_t* manifest_bytes() const { return d_.manifest_raw; }
    const Source& source() const { return d_.src; }

private:
    VerifiedPackage() {}
    VerifiedPackage(const VerifiedPackage&) = delete;
    VerifiedPackage& operator=(const VerifiedPackage&) = delete;
    friend VerifiedPackage* verify_package(const Source&, PackageError*);
    friend void free_verified(VerifiedPackage*);
    VerifiedData d_;
};

// ---- Parte 5c2: chunks (so sobre um VerifiedPackage) ----

// Quem descomprime um quadro zstd. A leitura de chunks confere tudo o que o indice assinado diz
// (limites, tamanho, SHA-256 do resultado); o decodificador so transforma bytes. Assim o zstd,
// que e a parte maior e mais exposta, pode rodar em outro processo sem privilegio (system/installd)
// sem que o processo que grava precise confiar nele.
// decode: le comp_size bytes do pacote em file_off (posicao no arquivo, ja conferida contra a regiao
// de dados) e escreve exatamente `size` bytes em out (kChunkSize bytes disponiveis). Devolve
// PkgError::Ok, ou o motivo (ChunkDecompressFailed, ChunkSizeMismatch, ReadFailed...).
struct FrameDecoder {
    PkgError (*decode)(void* ctx, uint64_t file_off, uint32_t comp_size, uint32_t size, uint8_t* out);
    void* ctx;
};

// Decodifica um quadro ja lido em memoria: exatamente um quadro zstd, sem sobra, declarando o tamanho
// do indice; saida limitada a 64 KiB. Usado pelo decodificador local e pelo filho do installd.
PkgError decode_frame(const uint8_t* comp, uint32_t comp_size, uint32_t size, uint8_t* out);

// O decodificador do proprio processo: pread na fonte do pacote + decode_frame.
// `holder` guarda o estado; o resultado vale enquanto holder e src viverem.
struct LocalDecoderState {
    const Source* src;
};
FrameDecoder local_decoder(LocalDecoderState* holder, const Source* src);

// Descomprime e confere o chunk k. out tem de ter kChunkSize bytes. So
// devolve true depois de conferir tamanho e SHA-256; em falha, out e zerado.
bool read_chunk_with(const VerifiedPackage& vp, const FrameDecoder& dec, uint32_t k, uint8_t* out,
                     uint32_t* n, PackageError* err);
bool read_chunk(const VerifiedPackage& vp, uint32_t k, uint8_t* out, uint32_t* n,
                PackageError* err);  // decodificador local

// Destino dos bytes de um arquivo. Devolve false para parar (disco cheio...).
typedef bool (*ChunkSink)(void* ctx, const uint8_t* data, size_t n);

// Percorre os chunks do arquivo i, em ordem, entregando cada um ja
// verificado. Memoria constante (um chunk por vez).
bool read_file_with(const VerifiedPackage& vp, const FrameDecoder& dec, uint32_t i, ChunkSink sink,
                    void* ctx, PackageError* err);
bool read_file(const VerifiedPackage& vp, uint32_t i, ChunkSink sink, void* ctx,
               PackageError* err);  // decodificador local
