// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O decodificador de quadros zstd em processo separado (docs/installd.md, "Dois processos").
//
// O filho sem privilegio (uid installd-child) nao le o pacote por conta propria: quem decide
// o que decodificar e o pai, que ja verificou a assinatura e a tabela de chunks. O filho recebe
// "decodifique comp_size bytes do arquivo em offset, esperando size bytes" e devolve os bytes
// (ou um motivo). Nao interpreta o formato do pacote nem toca no sistema de arquivos.
// O pai nunca confia na resposta: read_chunk_with confere o SHA-256 contra o indice assinado.
//
// Canal: socketpair SOCK_STREAM. Pedido (16 bytes, little endian): offset u64, comp_size u32, size u32.
// Resposta: status u32 (PkgError), n u32, e n bytes de dados se o status for Ok (n == size).
#pragma once
#include "package.h"

#include <sys/types.h>

// Corpo do filho: atende pedidos em `sock` lendo o pacote de `pkg_fd` ate o pai fechar o canal.
// Devolve 0 se o canal fechou limpo; outro valor se houve erro de E/S.
int decoder_serve(int sock, int pkg_fd);

// Lado do pai.
class RemoteDecoder {
public:
    explicit RemoteDecoder(int sock, int timeout_ms = 30000) : sock_(sock), timeout_ms_(timeout_ms) {}
    FrameDecoder decoder() { return FrameDecoder{&RemoteDecoder::thunk, this}; }
    // Por que o ultimo pedido falhou na E/S (0 = nunca falhou); para o log.
    int io_errno() const { return errno_; }

private:
    static PkgError thunk(void* ctx, uint64_t off, uint32_t comp_size, uint32_t size, uint8_t* out);
    PkgError call_once(uint64_t off, uint32_t comp_size, uint32_t size, uint8_t* out);
    PkgError call(uint64_t off, uint32_t comp_size, uint32_t size, uint8_t* out);
    int sock_;
    int timeout_ms_;
    int errno_ = 0;
    bool broken_ = false;  // depois de qualquer falha o canal pode estar fora de sincronia: nao usa mais
};
