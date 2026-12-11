// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// appserver.h: socket dos apps, uid do outro lado, ConnId, quedas e limites.
#include "appserver.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}
static int open_fds() {
    int n = 0;
    for (int fd = 0; fd < 512; fd++)
        if (fcntl(fd, F_GETFD) != -1) n++;
    return n;
}

static BgMsg mk_result() {
    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = kBgResult;
    return m;
}

struct Rec : AppHandler {
    struct M { ConnId c; uint32_t uid; BgMsg m; };
    std::vector<M> msgs;
    std::vector<ConnId> gones;
    AppServer* srv = nullptr;
    int send_after_drop = -1;  // resultado do send para a conexao recem derrubada
    ConnId drop_on_msg = 0;  // se != 0, o handler derruba essa conexao ao receber qualquer mensagem
    void message(ConnId c, uint32_t uid, const BgMsg& m) override {
        msgs.push_back({c, uid, m});
        if (drop_on_msg && srv) {
            srv->drop(drop_on_msg);
            send_after_drop = srv->send(drop_on_msg, mk_result()) ? 1 : 0;
        }
    }
    void gone(ConnId c) override { gones.push_back(c); }
};

static uint32_t g_uid = 10000;
static bool uid_fn(int, void*, uint32_t* u) { *u = g_uid; return true; }
static bool uid_fail(int, void*, uint32_t*) { return false; }

static BgMsg mk(uint32_t type, uint32_t kind, uint32_t uid) {
    BgMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.kind = kind;
    m.uid = uid;
    return m;
}
static bool send_bg(int fd, const BgMsg& m) {
    uint8_t b[kBgMaxSize];
    size_t n = 0;
    if (!bg_encode(m, BgDir::ToServer, b, sizeof b, &n)) return false;
    return send(fd, b, n, MSG_NOSIGNAL | MSG_DONTWAIT) == ssize_t(n);
}
// 1 lida, 0 nada, -1 fechada
static int recv_bg(int fd, BgMsg* m) {
    uint8_t b[kBgMaxSize + 8];
    const ssize_t n = recv(fd, b, sizeof b, MSG_DONTWAIT);
    if (n == 0) return -1;
    if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    return bg_decode(b, size_t(n), 0, BgDir::ToClient, m) == BgDecodeError::Ok ? 1 : -2;
}
// Conecta um cliente por socketpair; devolve a ponta do cliente e o ConnId (o ultimo aceito).
static int attach(AppServer& s, Rec& h, ConnId* id = nullptr) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) != 0) return -1;
    if (!s.add_client(sv[0])) { close(sv[1]); return -1; }
    if (id) {
        // o ConnId so aparece na primeira mensagem
        if (!send_bg(sv[1], mk(kBgOpen, 0, 10000))) return -1;
        s.poll(0);
        if (h.msgs.empty()) return -1;
        *id = h.msgs.back().c;
    }
    return sv[1];
}

static void test_basic() {
    Rec h;
    AppServer s(&h);
    h.srv = &s;
    s.set_uid_fn(uid_fn, nullptr);
    g_uid = 10007;
    ConnId a = 0;
    const int ca = attach(s, h, &a);
    check("aceita-e-entrega-com-o-uid-do-outro-lado", ca >= 0 && s.clients() == 1 && h.msgs.size() == 1 && h.msgs[0].uid == 10007 &&
                                                          h.msgs[0].m.type == kBgOpen && h.msgs[0].m.uid == 10000);
    g_uid = 1007;
    ConnId b = 0;
    const int cb = attach(s, h, &b);
    check("outro-cliente-outro-uid", cb >= 0 && s.clients() == 2 && h.msgs.back().uid == 1007 && a != b && a != 0 && b != 0);

    check("begin-chega", send_bg(ca, mk(kBgBegin, kBgAudio, 0)) && (s.poll(0), h.msgs.back().c == a && h.msgs.back().m.type == kBgBegin && h.msgs.back().m.kind == kBgAudio));
    check("end-chega", send_bg(cb, mk(kBgEnd, kBgTransfer, 0)) && (s.poll(0), h.msgs.back().c == b && h.msgs.back().m.type == kBgEnd));

    BgMsg r = mk(kBgResult, kBgAudio, 0);
    r.code = kBgOk;
    BgMsg got;
    check("resposta-so-para-quem-pediu", s.send(a, r) && recv_bg(ca, &got) == 1 && got.type == kBgResult && got.code == kBgOk && recv_bg(cb, &got) == 0);
    BgMsg o = mk(kBgOpenResult, 0, 10000);
    o.code = kOpenFailed;
    check("open-result", s.send(b, o) && recv_bg(cb, &got) == 1 && got.type == kBgOpenResult && got.uid == 10000 && got.code == kOpenFailed);
    check("send-em-conexao-que-nao-existe", !s.send(0xDEADBEEFu, r) && !s.send(0, r));
    check("mensagem-de-direcao-errada-nao-sai", !s.send(a, mk(kBgBegin, kBgAudio, 0)) && recv_bg(ca, &got) == 0 && s.clients() == 2);

    // queda do cliente: gone chamado uma vez
    close(ca);
    s.poll(0);
    check("eof-chama-gone-uma-vez", h.gones.size() == 1 && h.gones[0] == a && s.clients() == 1);
    check("send-depois-de-gone-falha", !s.send(a, r));
    s.poll(0);
    check("gone-nao-repete", h.gones.size() == 1);
    check("o-outro-continua", send_bg(cb, mk(kBgBegin, kBgTransfer, 0)) && (s.poll(0), h.msgs.back().c == b));
    close(cb);
    s.poll(0);
    check("segundo-gone", h.gones.size() == 2 && h.gones[1] == b && s.clients() == 0);
}

static void test_bad_input() {
    Rec h;
    AppServer s(&h);
    h.srv = &s;
    s.set_uid_fn(uid_fn, nullptr);
    g_uid = 10001;
    ConnId a = 0;
    const int ca = attach(s, h, &a);
    ConnId b = 0;
    const int cb = attach(s, h, &b);
    const size_t before = h.msgs.size();

    const uint8_t junk[3] = {1, 2, 3};
    (void)!send(ca, junk, sizeof junk, MSG_NOSIGNAL);
    s.poll(0);
    check("lixo-derruba-so-esse", h.gones.size() == 1 && h.gones[0] == a && s.clients() == 1 && h.msgs.size() == before);
    check("o-cliente-ve-o-fim", ({ BgMsg m; recv_bg(ca, &m) == -1; }));
    close(ca);

    // mensagem so do servidor para o cliente (direcao errada) tambem derruba
    uint8_t buf[kBgMaxSize];
    size_t n = 0;
    (void)bg_encode(mk(kBgResult, kBgAudio, 0), BgDir::ToClient, buf, sizeof buf, &n);
    (void)!send(cb, buf, n, MSG_NOSIGNAL);
    s.poll(0);
    check("direcao-errada-derruba", h.gones.size() == 2 && h.gones[1] == b && s.clients() == 0);
    close(cb);

    // grande demais
    ConnId c = 0;
    const int cc = attach(s, h, &c);
    uint8_t big[300];
    memset(big, 0, sizeof big);
    (void)!send(cc, big, sizeof big, MSG_NOSIGNAL);
    s.poll(0);
    check("grande-demais-derruba", h.gones.size() == 3 && s.clients() == 0);
    close(cc);

    // fd anexado: derruba e fecha o fd
    ConnId d = 0;
    const int cd = attach(s, h, &d);
    int p[2];
    (void)!pipe(p);
    (void)bg_encode(mk(kBgBegin, kBgAudio, 0), BgDir::ToServer, buf, sizeof buf, &n);
    union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr a; } u;
    struct iovec iov = {buf, n};
    struct msghdr mh;
    memset(&mh, 0, sizeof mh);
    mh.msg_iov = &iov;
    mh.msg_iovlen = 1;
    mh.msg_control = u.b;
    mh.msg_controllen = sizeof u.b;
    struct cmsghdr* cm = CMSG_FIRSTHDR(&mh);
    cm->cmsg_level = SOL_SOCKET;
    cm->cmsg_type = SCM_RIGHTS;
    cm->cmsg_len = CMSG_LEN(sizeof(int));
    memcpy(CMSG_DATA(cm), &p[0], sizeof(int));
    const size_t mb = h.msgs.size();
    (void)sendmsg(cd, &mh, MSG_NOSIGNAL);
    close(p[0]);
    s.poll(0);
    signal(SIGPIPE, SIG_IGN);
    check("fd-anexado-derruba-sem-entregar", h.gones.size() == 4 && h.msgs.size() == mb && s.clients() == 0);
    check("fd-anexado-foi-fechado", write(p[1], "x", 1) < 0 && errno == EPIPE);
    close(p[1]);
    close(cd);
}

static void test_limits_and_ids() {
    Rec h;
    AppServer s(&h);
    h.srv = &s;
    s.set_uid_fn(uid_fn, nullptr);
    g_uid = 10002;
    const int fds0 = open_fds();
    std::vector<int> cs;
    bool all = true;
    for (uint32_t i = 0; i < kServerMaxClients; i++) {
        const int c = attach(s, h);
        all = all && c >= 0;
        cs.push_back(c);
    }
    check("enche-ate-o-limite", all && s.clients() == kServerMaxClients);
    int sv[2];
    (void)socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv);
    check("passou-do-limite-recusa", !s.add_client(sv[0]) && s.clients() == kServerMaxClients);
    check("recusado-foi-fechado", ({ char x; recv(sv[1], &x, 1, MSG_DONTWAIT) == 0; }));
    close(sv[1]);
    for (int c : cs) close(c);
    for (int i = 0; i < 10 && s.clients() > 0; i++) s.poll(0);  // 16 eventos por rodada
    check("todos-saem", s.clients() == 0 && h.gones.size() == kServerMaxClients);
    check("sem-vazamento-de-fd", open_fds() == fds0);

    // ConnId nunca repete, mesmo com a vaga reaproveitada
    ConnId a = 0, b = 0;
    int ca = attach(s, h, &a);
    close(ca);
    s.poll(0);
    int cb = attach(s, h, &b);
    check("connid-novo-na-vaga-velha", a != 0 && b != 0 && a != b);
    BgMsg r = mk(kBgResult, kBgAudio, 0);
    check("resposta-para-connid-velho-nao-vai-para-o-novo", !s.send(a, r) && ({ BgMsg m; recv_bg(cb, &m) == 0; }));
    close(cb);
    s.poll(0);

    // uid que nao da para saber: recusa
    s.set_uid_fn(uid_fail, nullptr);
    int sv2[2];
    (void)socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv2);
    check("sem-uid-recusa", !s.add_client(sv2[0]) && s.clients() == 0 && ({ char x; recv(sv2[1], &x, 1, MSG_DONTWAIT) == 0; }));
    close(sv2[1]);
    check("fd-invalido-recusa", !s.add_client(-1));
}

static void test_handler_drops_and_full_queue() {
    Rec h;
    AppServer s(&h);
    h.srv = &s;
    s.set_uid_fn(uid_fn, nullptr);
    g_uid = 10003;
    ConnId a = 0, b = 0;
    const int ca = attach(s, h, &a);
    const int cb = attach(s, h, &b);
    // o handler derruba b ao receber qualquer mensagem de a
    h.drop_on_msg = b;
    check("a-fala", send_bg(ca, mk(kBgBegin, kBgAudio, 0)));
    s.poll(0);
    check("handler-derrubou-b-depois-do-evento", h.gones.size() == 1 && h.gones[0] == b && s.clients() == 1 && !s.send(b, mk(kBgResult, 0, 0)));
    check("send-para-conexao-derrubada-no-mesmo-evento-falha", h.send_after_drop == 0);
    h.drop_on_msg = 0;
    check("a-segue-vivo", send_bg(ca, mk(kBgEnd, kBgAudio, 0)) && (s.poll(0), h.msgs.back().c == a && h.msgs.back().m.type == kBgEnd));
    h.drop_on_msg = 0;
    h.srv = &s;
    // drop de conexao inexistente nao quebra
    s.drop(0xABCDEFu);
    s.poll(0);
    check("drop-de-inexistente-e-inofensivo", s.clients() == 1);
    // cliente que nao le: a fila enche, o envio falha e a conexao cai
    bool fell = false;
    BgMsg r = mk(kBgResult, kBgAudio, 0);
    for (int i = 0; i < 200000 && !fell; i++) fell = !s.send(a, r);
    s.poll(0);
    check("fila-cheia-derruba", fell && s.clients() == 0 && h.gones.back() == a);
    close(ca);
    close(cb);
}

static void test_flood() {
    // 200 mensagens de uma vez: atende em fatias de 64, nada se perde nem se duplica
    Rec h;
    AppServer s(&h);
    h.srv = &s;
    s.set_uid_fn(uid_fn, nullptr);
    g_uid = 10004;
    ConnId a = 0;
    const int ca = attach(s, h, &a);
    const size_t base = h.msgs.size();
    int sent = 0;
    for (int i = 0; i < 200; i++) sent += send_bg(ca, mk(kBgBegin, kBgAudio, 0)) ? 1 : 0;
    s.poll(0);
    check("uma-rodada-le-no-maximo-64", h.msgs.size() - base == kServerRecvPerEvent && sent >= 64);
    int guard = 0;
    while (h.msgs.size() - base < size_t(sent) && guard++ < 20) s.poll(0);
    check("o-resto-vem-nas-proximas", h.msgs.size() - base == size_t(sent) && s.clients() == 1);
    close(ca);
}

static void test_listener() {
    const char* t = getenv("TMPDIR");
    char dir[256];
    snprintf(dir, sizeof dir, "%s/appsd-as-XXXXXX", t && *t ? t : "/tmp");
    if (!mkdtemp(dir)) { check("pasta-temporaria", false); return; }
    const std::string path = std::string(dir) + "/appsd";
    Rec h;
    AppServer s(&h);
    h.srv = &s;
    check("escuta", s.listen_on(path.c_str()));
    check("segunda-escuta-recusada", !s.listen_on(path.c_str()));
    struct stat st;
    check("modo-0666", stat(path.c_str(), &st) == 0 && S_ISSOCK(st.st_mode) && (st.st_mode & 0777) == 0666);

    const int c = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path.c_str(), path.size());
    check("cliente-conecta", connect(c, (struct sockaddr*)&sa, sizeof sa) == 0);
    s.poll(100);
    check("servidor-aceita", s.clients() == 1);
    // o uid vem do SO_PEERCRED de verdade: e o nosso
    check("manda-e-recebe", send_bg(c, mk(kBgOpen, 0, 10000)) && (s.poll(100), h.msgs.size() == 1 && h.msgs[0].uid == uint32_t(geteuid())));
    BgMsg r = mk(kBgOpenResult, 0, 10000);
    r.code = kOpenOk;
    BgMsg got;
    check("responde", s.send(h.msgs[0].c, r) && recv_bg(c, &got) == 1 && got.type == kBgOpenResult);
    close(c);
    s.poll(100);
    check("fim-do-cliente", s.clients() == 0 && h.gones.size() == 1);

    uint32_t u = 0;
    int sv[2];
    (void)socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sv);
    check("peercred-uid", peercred_uid(sv[0], nullptr, &u) && u == uint32_t(geteuid()));
    check("peercred-em-fd-ruim", !peercred_uid(-1, nullptr, &u));
    close(sv[0]);
    close(sv[1]);

    // socket velho no caminho: substitui
    AppServer s2(&h);
    s.shutdown();
    check("shutdown-remove-o-socket", stat(path.c_str(), &st) != 0);
    check("nome-longo-demais", !s2.listen_on(std::string(200, 'a').c_str()) && !s2.listen_on(nullptr));
    check("pasta-que-nao-existe", !s2.listen_on("/naoexiste/xyz/appsd"));
    check("poll-depois-de-shutdown-nao-quebra", s.poll(0) == 0 && s.clients() == 0);
    rmdir(dir);
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    test_basic();
    test_bad_input();
    test_limits_and_ids();
    test_handler_drops_and_full_queue();
    test_flood();
    test_listener();
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
