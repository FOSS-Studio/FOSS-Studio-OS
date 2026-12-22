// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
#include "decoder.h"

#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

namespace {

constexpr size_t kReq = 16;
constexpr size_t kRepHdr = 8;

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint64_t le64(const uint8_t* p) { return uint64_t(le32(p)) | uint64_t(le32(p + 4)) << 32; }
void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i));
}
void put64(uint8_t* p, uint64_t v) {
    put32(p, uint32_t(v));
    put32(p + 4, uint32_t(v >> 32));
}

// Le exatamente n bytes. 1 = ok, 0 = fim do canal antes do primeiro byte, -1 = erro, fim no meio ou tempo esgotado.
int read_full(int fd, uint8_t* b, size_t n, int timeout_ms) {
    size_t got = 0;
    while (got < n) {
        if (timeout_ms >= 0) {
            struct pollfd p = {fd, POLLIN, 0};
            const int pr = poll(&p, 1, timeout_ms);
            if (pr < 0 && errno == EINTR) continue;
            if (pr <= 0) {
                if (pr == 0) errno = ETIMEDOUT;
                return -1;
            }
        }
        const ssize_t r = read(fd, b + got, n - got);
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) {
            if (got == 0) return 0;
            errno = ECONNRESET;
            return -1;
        }
        got += size_t(r);
    }
    return 1;
}

// `sock_send`: no lado do worker usa send(MSG_NOSIGNAL), para um filho morto nao matar o worker com
// SIGPIPE. O filho usa write(): o filtro seccomp so libera read/write, nao sendto.
bool write_full(int fd, const uint8_t* b, size_t n, bool sock_send) {
    size_t put = 0;
    while (put < n) {
        const ssize_t w = sock_send ? send(fd, b + put, n - put, MSG_NOSIGNAL) : write(fd, b + put, n - put);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        put += size_t(w);
    }
    return true;
}

bool pread_full(int fd, uint8_t* b, size_t n, uint64_t off) {
    size_t got = 0;
    while (got < n) {
        const ssize_t r = pread(fd, b + got, n - got, off_t(off + got));
        if (r < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        if (r == 0) return false;
        got += size_t(r);
    }
    return true;
}

bool reply(int sock, PkgError st, const uint8_t* data, uint32_t n) {
    uint8_t h[kRepHdr];
    put32(h, uint32_t(st));
    put32(h + 4, st == PkgError::Ok ? n : 0);
    return write_full(sock, h, sizeof h, false) && (st != PkgError::Ok || write_full(sock, data, n, false));
}

// So estes motivos atravessam o canal; qualquer outro vira "quadro recusado".
PkgError sane(uint32_t v) {
    switch (PkgError(v)) {
    case PkgError::Ok:
    case PkgError::BadChunkSize:
    case PkgError::ChunkDecompressFailed:
    case PkgError::ChunkSizeMismatch:
    case PkgError::ReadFailed:
        return PkgError(v);
    default:
        return PkgError::ChunkDecompressFailed;
    }
}

}  // namespace

int decoder_serve(int sock, int pkg_fd) {
    // Os buffers ficam aqui, na pilha, antes de qualquer filtro: o filho nao precisa alocar nada.
    uint8_t comp[kChunkSize + 1024];
    uint8_t out[kChunkSize];
    for (;;) {
        uint8_t rq[kReq];
        const int r = read_full(sock, rq, sizeof rq, -1);
        if (r == 0) return 0;
        if (r < 0) return 1;
        const uint64_t off = le64(rq);
        const uint32_t csz = le32(rq + 8), sz = le32(rq + 12);
        PkgError st = PkgError::Ok;
        if (csz < 1 || csz > sizeof comp || sz < 1 || sz > kChunkSize) st = PkgError::BadChunkSize;
        else if (off > (uint64_t(1) << 62) || !pread_full(pkg_fd, comp, csz, off)) st = PkgError::ReadFailed;
        else st = decode_frame(comp, csz, sz, out);
        if (!reply(sock, st, out, sz)) return 1;
    }
}

PkgError RemoteDecoder::thunk(void* ctx, uint64_t off, uint32_t comp_size, uint32_t size, uint8_t* out) {
    return static_cast<RemoteDecoder*>(ctx)->call(off, comp_size, size, out);
}

PkgError RemoteDecoder::call(uint64_t off, uint32_t comp_size, uint32_t size, uint8_t* out) {
    if (broken_) return PkgError::ReadFailed;
    const PkgError r = call_once(off, comp_size, size, out);
    if (r != PkgError::Ok && errno_ != 0) broken_ = true;
    return r;
}

PkgError RemoteDecoder::call_once(uint64_t off, uint32_t comp_size, uint32_t size, uint8_t* out) {
    uint8_t rq[kReq];
    put64(rq, off);
    put32(rq + 8, comp_size);
    put32(rq + 12, size);
    if (!write_full(sock_, rq, sizeof rq, true)) {
        errno_ = errno;
        return PkgError::ReadFailed;
    }
    uint8_t h[kRepHdr];
    if (read_full(sock_, h, sizeof h, timeout_ms_) != 1) {
        errno_ = errno ? errno : ECONNRESET;
        return PkgError::ReadFailed;
    }
    const PkgError st = sane(le32(h));
    const uint32_t n = le32(h + 4);
    if (st != PkgError::Ok) {
        if (n != 0) {  // protocolo violado
            errno_ = EPROTO;
            return PkgError::ChunkDecompressFailed;
        }
        return st;
    }
    if (n != size) {  // o filho diz "ok" com tamanho diferente do pedido: nao leio nada
        errno_ = EPROTO;
        return PkgError::ChunkSizeMismatch;
    }
    if (read_full(sock_, out, n, timeout_ms_) != 1) {
        errno_ = errno ? errno : ECONNRESET;
        return PkgError::ReadFailed;
    }
    return PkgError::Ok;
}
