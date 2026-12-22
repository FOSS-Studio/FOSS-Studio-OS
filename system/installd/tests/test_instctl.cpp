// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// instctl contra um "installd" falso: uso, falta de socket, respostas estranhas, timeout.
#include "fixture.h"
#include "instctl.h"
#include "msg.h"

#include <initializer_list>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static int listen_on(const char* path) {
    unlink(path);
    const int s = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(path) >= sizeof a.sun_path) return -1;
    memcpy(a.sun_path, path, strlen(path));
    if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(s, 4) != 0) return -1;
    return s;
}

// modo: 0 = Ok, 1 = recusa Failed, 2 = fecha sem responder, 3 = lixo, 4 = mudo, 5 = Ok de REMOVE
static pid_t fake_server(int ls, int mode) {
    const pid_t p = fork();
    if (p != 0) return p;
    const int c = accept(ls, nullptr, nullptr);
    uint8_t rb[kInstMaxSize + 1];
    char ctl[256];
    struct iovec iov = {rb, sizeof rb};
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = ctl;
    mh.msg_controllen = sizeof ctl;
    const ssize_t n = recvmsg(c, &mh, 0);
    InstMsg req;
    int nfds = 0;
    for (struct cmsghdr* h = CMSG_FIRSTHDR(&mh); h; h = CMSG_NXTHDR(&mh, h))
        if (h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS) nfds = int((h->cmsg_len - CMSG_LEN(0)) / sizeof(int));
    if (n <= 0 || inst_decode(rb, size_t(n), uint32_t(nfds), InstDir::ToServer, &req) != InstDecodeError::Ok) _exit(9);
    if (mode == 2) _exit(0);
    if (mode == 4) { sleep(5); _exit(0); }
    if (mode == 3) {
        const uint8_t junk[5] = {9, 9, 9, 9, 9};
        if (send(c, junk, sizeof junk, 0) < 0) _exit(8);
        _exit(0);
    }
    InstMsg r;
    memset(&r, 0, sizeof r);
    r.type = kInstResult;
    if (mode == 1) {
        r.code = kInstFailed;
        r.lib = 3;
        snprintf(r.text, sizeof r.text, "pacote ruim");
    } else {
        r.code = kInstOk;
        r.uid = req.type == kInstInstall ? 10042 : 0;
        r.updated = req.flags & 1 && req.type == kInstInstall ? 1 : 0;
        snprintf(r.text, sizeof r.text, "tudo certo%s (uid %u)", req.flags ? " com flag" : "", unsigned(r.uid));
    }
    uint8_t b[kInstMaxSize];
    size_t m = 0;
    if (!inst_encode(r, InstDir::ToClient, b, sizeof b, &m) || send(c, b, m, 0) < 0) _exit(7);
    _exit(0);
}

static char g_out[400], g_err[400];
static int ctl(const char* sock, std::initializer_list<const char*> args, int timeout_ms = 5000, bool with_s = true) {
    const char* v[16] = {"instctl"};
    int n = 1;
    if (with_s) { v[n++] = "-s"; v[n++] = sock; }
    for (const char* a : args) v[n++] = a;
    char po[400], pe[400];
    snprintf(po, sizeof po, "%s.o", sock);
    snprintf(pe, sizeof pe, "%s.e", sock);
    const int fo = open(po, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    const int fe = open(pe, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    const int rc = instctl_run(n, const_cast<char**>(v), fo, fe, timeout_ms);
    close(fo);
    close(fe);
    auto rd = [](const char* p, char* b, size_t c) {
        const int f = open(p, O_RDONLY);
        const ssize_t r = f >= 0 ? read(f, b, c - 1) : 0;
        if (f >= 0) close(f);
        b[r > 0 ? r : 0] = 0;
    };
    rd(po, g_out, sizeof g_out);
    rd(pe, g_err, sizeof g_err);
    return rc;
}

int main() {
    Fixture fx;
    if (!fx.init()) { printf("FALHOU init\n"); return 1; }
    char sock[300], app[300];
    snprintf(sock, sizeof sock, "%s/s", fx.base);
    snprintf(app, sizeof app, "%s/x.app", fx.base);
    Fixture::wr(app, "qualquer coisa", 14, 0644);

    check("sem-argumentos", ctl(sock, {}, 5000, false) == kInstctlUsage && strstr(g_err, "uso:"));
    check("comando-desconhecido", ctl(sock, {"abrir"}) == kInstctlUsage);
    check("install-sem-arquivo", ctl(sock, {"install"}) == kInstctlUsage);
    check("install-flag-desconhecida", ctl(sock, {"install", app, "--force"}) == kInstctlUsage);
    check("remove-sem-id", ctl(sock, {"remove"}) == kInstctlUsage);
    check("remove-flag-desconhecida", ctl(sock, {"remove", "a.b", "--downgrade"}) == kInstctlUsage);
    check("arquivo-que-nao-existe", ctl(sock, {"install", "/nao/existe.app"}) == kInstctlUsage && strstr(g_err, "nao abri"));
    {
        char longid[300];
        memset(longid, 'a', sizeof longid - 1);
        longid[sizeof longid - 1] = 0;
        check("id-longo-demais", ctl(sock, {"remove", longid}) == kInstctlUsage);
    }
    check("sem-installd-no-ar", ctl(sock, {"install", app}) == kInstctlNoLink && strstr(g_err, "nao conectei"));

    int ls = listen_on(sock);
    check("servidor-falso", ls >= 0);
    pid_t p = fake_server(ls, 0);
    check("instalado-imprime-uid", ctl(sock, {"install", app}) == kInstctlOk && strstr(g_out, "tudo certo (uid 10042)"));
    waitpid(p, nullptr, 0);
    p = fake_server(ls, 0);
    check("downgrade-vira-flag", ctl(sock, {"install", app, "--downgrade"}) == kInstctlOk && strstr(g_out, "com flag") && strstr(g_out, "atualizado"));
    waitpid(p, nullptr, 0);
    p = fake_server(ls, 0);
    check("remove-imprime-texto", ctl(sock, {"remove", "br.exemplo.app", "--keep-data"}) == kInstctlOk && strstr(g_out, "tudo certo com flag"));
    waitpid(p, nullptr, 0);
    p = fake_server(ls, 1);
    check("recusa-vai-no-stderr", ctl(sock, {"install", app}) == kInstctlRefused && strstr(g_err, "recusado: pacote ruim") && g_out[0] == 0);
    waitpid(p, nullptr, 0);
    p = fake_server(ls, 2);
    check("conexao-fechada-sem-resposta", ctl(sock, {"install", app}) == kInstctlNoLink && strstr(g_err, "fechou"));
    waitpid(p, nullptr, 0);
    p = fake_server(ls, 3);
    check("resposta-invalida", ctl(sock, {"install", app}) == kInstctlNoLink && strstr(g_err, "invalida"));
    waitpid(p, nullptr, 0);
    p = fake_server(ls, 4);
    check("tempo-esgotado", ctl(sock, {"install", app}, 300) == kInstctlNoLink && strstr(g_err, "a tempo"));
    kill(p, SIGKILL);
    waitpid(p, nullptr, 0);
    close(ls);

    fx.cleanup();
    if (failures) printf("%d teste(s) falharam\n", failures);
    else printf("todos os testes passaram\n");
    return failures ? 1 : 0;
}
