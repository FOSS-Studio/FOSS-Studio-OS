// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O decodificador em processo separado: o que o pai aceita, e o que faz quando o filho mente ou morre.
#include "decoder.h"
#include "fixture.h"
#include "package.h"

#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

struct FdSrc { int fd; };
static bool fd_read(void* c, uint64_t off, void* b, size_t n) {
    return pread(static_cast<FdSrc*>(c)->fd, b, n, off_t(off)) == ssize_t(n);
}

static void put32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = uint8_t(v >> (8 * i)); }

// Filho que segue o protocolo de verdade.
static pid_t spawn_real(int pkg_fd, int* parent_sock) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) return -1;
    const pid_t p = fork();
    if (p == 0) {
        close(sv[0]);
        _exit(decoder_serve(sv[1], pkg_fd));
    }
    close(sv[1]);
    *parent_sock = sv[0];
    return p;
}

// Filho mentiroso: le um pedido e responde com os bytes crus `reply` (e depois fica esperando ou sai).
static pid_t spawn_liar(const uint8_t* reply, size_t n, bool then_silent, int* parent_sock) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) return -1;
    const pid_t p = fork();
    if (p == 0) {
        close(sv[0]);
        uint8_t rq[16];
        if (read(sv[1], rq, sizeof rq) != 16) _exit(1);
        if (n) {
            const ssize_t w = write(sv[1], reply, n);
            (void)w;
        }
        if (then_silent) pause();
        _exit(0);
    }
    close(sv[1]);
    *parent_sock = sv[0];
    return p;
}

static void finish(pid_t p, int sock) {
    close(sock);
    kill(p, SIGKILL);
    int st;
    waitpid(p, &st, 0);
}

int main() {
    Fixture fx;
    if (!fx.init()) { printf("FALHOU init\n"); return 1; }
    char pkg[300];
    check("monta-pacote-de-varios-chunks", fx.make_pkg("br.exemplo.app", "1.0.0", 5, 200, pkg, sizeof pkg));
    const int fd = open(pkg, O_RDONLY);
    struct stat st;
    fstat(fd, &st);
    FdSrc fs{fd};
    Source src{fd_read, &fs, uint64_t(st.st_size)};
    PackageError pe;
    VerifiedPackage* vp = verify_package(src, &pe);
    check("pacote-verificado", vp != nullptr);
    if (!vp) return 1;
    const uint32_t nchunks = vp->index().chunk_count;
    check("tem-varios-chunks", nchunks >= 3);

    {  // o filho de verdade devolve o mesmo que o decodificador local
        int sock;
        const pid_t p = spawn_real(fd, &sock);
        RemoteDecoder rd(sock);
        const FrameDecoder dec = rd.decoder();
        bool all = true;
        uint8_t a[kChunkSize], b[kChunkSize];
        for (uint32_t k = 0; k < nchunks && all; k++) {
            uint32_t na = 0, nb = 0;
            PackageError e1, e2;
            all = read_chunk_with(*vp, dec, k, a, &na, &e1) && read_chunk(*vp, k, b, &nb, &e2) && na == nb && memcmp(a, b, na) == 0;
        }
        check("remoto-igual-ao-local-em-todos-os-chunks", all);
        // varios pedidos seguidos no mesmo canal ja foram feitos acima; agora o fim do canal
        close(sock);
        int ws = 0;
        waitpid(p, &ws, 0);
        check("filho-sai-limpo-quando-o-canal-fecha", WIFEXITED(ws) && WEXITSTATUS(ws) == 0);
    }
    {  // pedidos absurdos direto ao filho
        int sock;
        const pid_t p = spawn_real(fd, &sock);
        RemoteDecoder rd(sock);
        uint8_t out[kChunkSize];
        check("tamanho-descomprimido-zero", rd.decoder().decode(rd.decoder().ctx, 64, 10, 0, out) == PkgError::BadChunkSize);
        check("tamanho-descomprimido-acima-do-chunk", rd.decoder().decode(rd.decoder().ctx, 64, 10, kChunkSize + 1, out) == PkgError::BadChunkSize);
        check("tamanho-comprimido-acima", rd.decoder().decode(rd.decoder().ctx, 64, kChunkSize + 1025, 10, out) == PkgError::BadChunkSize);
        check("offset-fora-do-arquivo", rd.decoder().decode(rd.decoder().ctx, uint64_t(1) << 40, 10, 10, out) == PkgError::ReadFailed);
        check("lixo-nao-e-quadro", rd.decoder().decode(rd.decoder().ctx, 0, 40, 40, out) == PkgError::ChunkDecompressFailed);
        finish(p, sock);
    }
    {  // um chunk real, mas o pai pede tamanho diferente do declarado no quadro
        int sock;
        const pid_t p = spawn_real(fd, &sock);
        RemoteDecoder rd(sock);
        const ChunkEntry c = chunk_entry(vp->index(), 0);
        uint8_t out[kChunkSize];
        const uint64_t off = vp->layout().data_off + c.offset;
        check("tamanho-diferente-do-quadro", rd.decoder().decode(rd.decoder().ctx, off, c.comp_size, c.size - 1, out) == PkgError::ChunkSizeMismatch);
        check("quadro-certo-depois-de-recusa-ainda-funciona", rd.decoder().decode(rd.decoder().ctx, off, c.comp_size, c.size, out) == PkgError::Ok);
        finish(p, sock);
    }
    {  // filho que mente: diz ok com bytes errados -> o SHA-256 do indice pega
        int sock;
        uint8_t reply[8 + kChunkSize];
        const ChunkEntry c = chunk_entry(vp->index(), 0);
        put32(reply, 0);
        put32(reply + 4, c.size);
        memset(reply + 8, 0x41, c.size);
        const pid_t p = spawn_liar(reply, 8 + c.size, false, &sock);
        RemoteDecoder rd(sock);
        uint8_t out[kChunkSize];
        uint32_t n = 0;
        PackageError e;
        check("filho-mentiroso-bytes-errados-recusado", !read_chunk_with(*vp, rd.decoder(), 0, out, &n, &e) && e.code == PkgError::ChunkHashMismatch && n == 0);
        bool zero = true;
        for (size_t i = 0; i < kChunkSize; i++) zero = zero && out[i] == 0;
        check("filho-mentiroso-nao-deixa-bytes-no-buffer", zero);
        finish(p, sock);
    }
    {  // filho que diz ok com tamanho diferente do pedido
        int sock;
        uint8_t reply[8];
        put32(reply, 0);
        put32(reply + 4, 5);
        const pid_t p = spawn_liar(reply, 8, false, &sock);
        RemoteDecoder rd(sock);
        uint8_t out[kChunkSize];
        check("filho-diz-tamanho-diferente", rd.decoder().decode(rd.decoder().ctx, 64, 10, 10, out) == PkgError::ChunkSizeMismatch && rd.io_errno() == EPROTO);
        check("canal-estragado-nao-e-reusado", rd.decoder().decode(rd.decoder().ctx, 64, 10, 10, out) == PkgError::ReadFailed);
        finish(p, sock);
    }
    {  // status de erro com dados anexados, e status inventado
        int sock;
        uint8_t reply[8];
        put32(reply, 2);
        put32(reply + 4, 7);
        pid_t p = spawn_liar(reply, 8, false, &sock);
        RemoteDecoder rd(sock);
        uint8_t out[kChunkSize];
        check("erro-com-tamanho-e-violacao", rd.decoder().decode(rd.decoder().ctx, 64, 10, 10, out) == PkgError::ChunkDecompressFailed && rd.io_errno() == EPROTO);
        finish(p, sock);
        put32(reply, 200);
        put32(reply + 4, 0);
        p = spawn_liar(reply, 8, false, &sock);
        RemoteDecoder rd2(sock);
        check("status-inventado-vira-quadro-recusado", rd2.decoder().decode(rd2.decoder().ctx, 64, 10, 10, out) == PkgError::ChunkDecompressFailed);
        finish(p, sock);
    }
    {  // filho que morre sem responder, e filho que nao responde nunca
        int sock;
        pid_t p = spawn_liar(nullptr, 0, false, &sock);
        RemoteDecoder rd(sock);
        uint8_t out[kChunkSize];
        check("filho-morreu-sem-responder", rd.decoder().decode(rd.decoder().ctx, 64, 10, 10, out) == PkgError::ReadFailed);
        finish(p, sock);
        p = spawn_liar(nullptr, 0, true, &sock);
        RemoteDecoder rd2(sock, 150);
        check("filho-mudo-estoura-o-tempo", rd2.decoder().decode(rd2.decoder().ctx, 64, 10, 10, out) == PkgError::ReadFailed && rd2.io_errno() == ETIMEDOUT);
        finish(p, sock);
        uint8_t half[4] = {0, 0, 0, 0};
        p = spawn_liar(half, 4, false, &sock);
        RemoteDecoder rd3(sock);
        check("resposta-pela-metade", rd3.decoder().decode(rd3.decoder().ctx, 64, 10, 10, out) == PkgError::ReadFailed);
        finish(p, sock);
    }
    {  // o pai fechou o canal no meio: decoder_serve termina com erro de E/S, nao trava
        int sv[2];
        socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
        const pid_t p = fork();
        if (p == 0) {
            close(sv[0]);
            _exit(decoder_serve(sv[1], fd) == 1 ? 0 : 9);
        }
        close(sv[1]);
        const uint8_t part[5] = {1, 2, 3, 4, 5};
        const ssize_t w = write(sv[0], part, sizeof part);
        (void)w;
        close(sv[0]);
        int ws = 0;
        waitpid(p, &ws, 0);
        check("pedido-pela-metade-encerra-o-filho", WIFEXITED(ws) && WEXITSTATUS(ws) == 0);
    }

    free_verified(vp);
    close(fd);
    fx.cleanup();
    if (failures) printf("%d teste(s) falharam\n", failures);
    else printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
