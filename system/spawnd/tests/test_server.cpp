// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// SpawnServer (server.h): canal appsd <-> spawnd, com um SpawnBackend falso.
#include "server.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

static uint64_t rs = 0x2545F4914F6CDD1Dull;
static uint64_t rnd() { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return rs; }

static int nfd() {
    DIR* d = opendir("/proc/self/fd");
    int n = 0;
    while (d && readdir(d)) n++;
    if (d) closedir(d);
    return n;
}

// ---- backend falso: uids 10000 a 10015 --------------------------------------
struct FakeBe : SpawnBackend {
    bool inst[16];
    uint32_t spawn_code[16];
    int n_installed, n_spawn, n_kill, n_state;
    uint32_t last_kill, last_state_uid, last_state;
    bool out_of_range_query;
    void reset() {
        for (int i = 0; i < 16; i++) { inst[i] = true; spawn_code[i] = kSpOk; }
        n_installed = n_spawn = n_kill = n_state = 0;
        last_kill = last_state_uid = last_state = 0;
        out_of_range_query = false;
    }
    static bool ok(uint32_t uid) { return uid >= 10000 && uid < 10016; }
    bool installed(uint32_t uid) override {
        n_installed++;
        if (!ok(uid)) { out_of_range_query = true; return true; }
        return inst[uid - 10000];
    }
    uint32_t spawn(uint32_t uid) override {
        n_spawn++;
        return ok(uid) ? spawn_code[uid - 10000] : kSpFailed;
    }
    void kill_app(uint32_t uid) override { n_kill++; last_kill = uid; }
    void set_state(uint32_t uid, uint32_t st) override { n_state++; last_state_uid = uid; last_state = st; }
};

static FakeBe BE;
static uint32_t g_uid = 1002;
static bool uid_tbl(int, void*, uint32_t* u) { *u = g_uid; return true; }

static SpMsg mk(uint32_t type, uint32_t uid, uint32_t state = 0) {
    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.uid = uid;
    m.state = state;
    return m;
}

// Cliente (appsd de mentira) ligado ao servidor por socketpair.
static int connect_client(SpawnServer& s) {
    int sv[2];
    if (socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) != 0) return -1;
    if (!s.add_client(sv[0])) { close(sv[1]); return -1; }
    return sv[1];
}
static bool send_sp(int c, const SpMsg& m) {
    uint8_t b[kSpMaxSize];
    size_t n = 0;
    if (!sp_encode(m, SpDir::ToServer, b, sizeof b, &n)) return false;
    return send(c, b, n, MSG_NOSIGNAL | MSG_DONTWAIT) == ssize_t(n);  // nunca bloqueia: fila cheia = false
}
// 1 = mensagem lida, 0 = nada (EAGAIN), -1 = conexao fechada (EOF) ou erro
static int recv_sp(int c, SpMsg* m) {
    uint8_t b[kSpMaxSize + 8];
    const ssize_t n = recv(c, b, sizeof b, MSG_DONTWAIT);
    if (n == 0) return -1;
    if (n < 0) return (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
    return sp_decode(b, size_t(n), 0, SpDir::ToClient, m) == SpDecodeError::Ok ? 1 : -2;
}
static bool rt(SpawnServer& s, int c, const SpMsg& req, SpMsg* rep) {
    if (!send_sp(c, req)) return false;
    s.poll(0);
    return recv_sp(c, rep) == 1;
}
static bool raw(SpawnServer& s, int c, const uint8_t* p, size_t n) {
    const bool ok = send(c, p, n, MSG_NOSIGNAL) == ssize_t(n);
    s.poll(0);
    return ok;
}

static void test_spawn_paths() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    const int c = connect_client(S);
    check("conecta", c >= 0 && S.connected());
    SpMsg r;
    check("spawn-ok", rt(S, c, mk(kSpSpawn, 10000), &r) && r.type == kSpResult && r.uid == 10000 && r.code == kSpOk);
    check("spawn-ok-backend", BE.n_spawn == 1 && S.table().running(10000) && S.table().count() == 1);
    check("spawn-de-novo-4", rt(S, c, mk(kSpSpawn, 10000), &r) && r.code == kSpRunning && BE.n_spawn == 1);
    BE.inst[1] = false;
    check("spawn-nao-instalado-2", rt(S, c, mk(kSpSpawn, 10001), &r) && r.code == kSpNotInstalled && BE.n_spawn == 1 && !S.table().running(10001));
    check("spawn-uid-baixo-1", rt(S, c, mk(kSpSpawn, 9999), &r) && r.code == kSpBadUid);
    check("spawn-uid-alto-1", rt(S, c, mk(kSpSpawn, 20000), &r) && r.code == kSpBadUid);
    check("spawn-uid-zero-1", rt(S, c, mk(kSpSpawn, 0), &r) && r.code == kSpBadUid);
    check("backend-so-ve-uid-de-app", !BE.out_of_range_query && BE.n_installed == 3);
    BE.spawn_code[2] = kSpFailed;
    check("spawn-falhou-3", rt(S, c, mk(kSpSpawn, 10002), &r) && r.code == kSpFailed && !S.table().running(10002));
    BE.spawn_code[2] = kSpRunning;  // qualquer coisa que nao seja Ok vira 3
    check("spawn-codigo-estranho-vira-3", rt(S, c, mk(kSpSpawn, 10002), &r) && r.code == kSpFailed && !S.table().running(10002));
    BE.spawn_code[2] = kSpOk;
    check("spawn-de-novo-depois-de-falha", rt(S, c, mk(kSpSpawn, 10002), &r) && r.code == kSpOk && S.table().running(10002));
    check("resposta-tem-uid-do-pedido", rt(S, c, mk(kSpSpawn, 10003), &r) && r.uid == 10003);
    check("conta-3", S.table().count() == 3);
    close(c);
}

static void test_kill_state() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    const int c = connect_client(S);
    SpMsg r;
    (void)rt(S, c, mk(kSpSpawn, 10004), &r);
    check("kill-sem-resposta", send_sp(c, mk(kSpKill, 10004)) && (S.poll(0), recv_sp(c, &r) == 0));
    check("kill-chama-backend", BE.n_kill == 1 && BE.last_kill == 10004);
    check("kill-nao-libera-uid", S.table().running(10004));
    check("kill-app-parado-ignorado", send_sp(c, mk(kSpKill, 10005)) && (S.poll(0), BE.n_kill == 1));
    check("kill-uid-ruim-ignorado", send_sp(c, mk(kSpKill, 99)) && (S.poll(0), BE.n_kill == 1 && S.connected()));
    check("estado-bg", send_sp(c, mk(kSpSetState, 10004, kSpBackground)) && (S.poll(0), BE.n_state == 1 && BE.last_state_uid == 10004 && BE.last_state == kSpBackground));
    check("estado-fg", send_sp(c, mk(kSpSetState, 10004, kSpForeground)) && (S.poll(0), BE.n_state == 2 && BE.last_state == kSpForeground));
    check("estado-app-parado-ignorado", send_sp(c, mk(kSpSetState, 10005, kSpBackground)) && (S.poll(0), BE.n_state == 2));
    check("estado-sem-resposta", recv_sp(c, &r) == 0);
    check("ainda-conectado", S.connected());
    close(c);
}

// Quem conecta depois (appsd reiniciado) recebe um LIVE por app que roda, com o estado.
static uint8_t* filler_buf_sink() {
    static uint8_t b[kSpMaxSize + 8];
    return b;
}

static void test_live() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    int c = connect_client(S);
    SpMsg r;
    check("live-sem-apps-nao-manda-nada", recv_sp(c, &r) == 0);
    (void)rt(S, c, mk(kSpSpawn, 10000), &r);
    (void)rt(S, c, mk(kSpSpawn, 10002), &r);
    (void)rt(S, c, mk(kSpSpawn, 10005), &r);
    (void)rt(S, c, mk(kSpSpawn, 10007), &r);
    check("live-estado-vai-para-a-tabela", send_sp(c, mk(kSpSetState, 10002, kSpBackground)) && (S.poll(0), true) &&
                                               S.table().state_of(10002) == kSpBackground && S.table().state_of(10000) == kSpForeground);
    check("live-set-state-de-quem-nao-roda-nao-grava", send_sp(c, mk(kSpSetState, 10009, kSpBackground)) && (S.poll(0), true) &&
                                                          S.table().state_of(10009) == kSpForeground);
    check("live-nao-e-reenviado-ao-cliente-atual", recv_sp(c, &r) == 0);
    (void)S.notify_exited(10007, kSpExit, 0);
    recv_sp(c, &r);  // o EXITED
    close(c);
    S.poll(0);
    check("live-appsd-saiu", !S.connected() && S.table().count() == 3);
    c = connect_client(S);
    check("live-conectou", c >= 0 && S.connected());
    SpMsg a, b, d, e;
    check("live-tres-apps", recv_sp(c, &a) == 1 && recv_sp(c, &b) == 1 && recv_sp(c, &d) == 1 && recv_sp(c, &e) == 0);
    check("live-em-ordem-de-uid", a.type == kSpLive && a.uid == 10000 && b.uid == 10002 && d.uid == 10005);
    check("live-com-estado", a.state == kSpForeground && b.state == kSpBackground && d.state == kSpForeground);
    check("live-sem-o-app-que-morreu", a.uid != 10007 && b.uid != 10007 && d.uid != 10007);
    check("live-so-os-campos-do-live", a.code == 0 && a.how == 0 && a.value == 0);
    // depois do LIVE a conversa segue normal
    check("live-spawn-de-quem-ja-roda-4", rt(S, c, mk(kSpSpawn, 10002), &r) && r.type == kSpResult && r.code == kSpRunning);
    check("live-kill-de-adotado-vale", send_sp(c, mk(kSpKill, 10005)) && (S.poll(0), true) && BE.n_kill == 1 && BE.last_kill == 10005);
    check("live-set-state-de-adotado-vale", send_sp(c, mk(kSpSetState, 10000, kSpBackground)) && (S.poll(0), true) &&
                                                BE.last_state_uid == 10000 && BE.last_state == kSpBackground);
    // o estado muda no novo appsd e a terceira conexao ve o estado mais novo
    close(c);
    S.poll(0);
    c = connect_client(S);
    SpMsg x, y, z;
    check("live-ve-o-estado-mais-novo", recv_sp(c, &x) == 1 && recv_sp(c, &y) == 1 && recv_sp(c, &z) == 1 && x.uid == 10000 &&
                                          x.state == kSpBackground && y.state == kSpBackground && z.state == kSpForeground);
    // o app que morre e volta nasce em primeiro plano
    (void)S.notify_exited(10002, kSpExit, 0);
    recv_sp(c, &r);
    (void)rt(S, c, mk(kSpSpawn, 10002), &r);
    close(c);
    S.poll(0);
    c = connect_client(S);
    SpMsg p, q, w;
    check("live-app-novo-do-mesmo-uid-em-primeiro-plano", recv_sp(c, &p) == 1 && recv_sp(c, &q) == 1 && recv_sp(c, &w) == 1 && q.uid == 10002 &&
                                                         q.state == kSpForeground);
    close(c);
    S.poll(0);
    // outro uid tentando conectar nao ve nada
    g_uid = 1500;
    int sv[2];
    check("live-uid-errado-nao-recebe", socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) == 0 && !S.add_client(sv[0]) &&
                                           recv_sp(sv[1], &r) == -1);
    close(sv[1]);
    g_uid = 1002;
}

// Muitos apps vivos e uma conexao que nao aguenta: cai, e quem reconecta recebe tudo de novo.
static void test_live_overflow() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    int c = connect_client(S);
    SpMsg r;
    for (uint32_t u = 10000; u < 10016; u++) (void)rt(S, c, mk(kSpSpawn, u), &r);
    close(c);
    S.poll(0);
    check("live-excesso-tabela-cheia", S.table().count() == 16);
    int sv[2];
    bool ok = socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, sv) == 0;
    // a fila do cliente ja esta cheia: o primeiro LIVE nao cabe e a conexao cai
    const uint8_t filler[16] = {};
    int filled = 0;
    while (ok && send(sv[0], filler, sizeof filler, MSG_DONTWAIT | MSG_NOSIGNAL) == ssize_t(sizeof filler)) filled++;
    check("live-excesso-fila-encheu", filled > 0);
    ok = ok && S.add_client(sv[0]);
    check("live-excesso-conexao-cai", ok && !S.connected());
    int dropped = 0;
    while (recv(sv[1], filler_buf_sink(), 16, MSG_DONTWAIT) > 0) dropped++;
    check("live-excesso-nada-do-live-entrou", dropped == filled);
    close(sv[1]);
    S.poll(0);
    int c2 = connect_client(S);
    int again = 0;
    while (recv_sp(c2, &r) == 1) again++;
    check("live-excesso-quem-reconecta-recebe", S.connected() && again == 16);
    close(c2);
}

static void test_exited() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    const int c = connect_client(S);
    SpMsg r;
    (void)rt(S, c, mk(kSpSpawn, 10006), &r);
    check("exited-app-parado-falha", !S.notify_exited(10007, kSpExit, 0) && recv_sp(c, &r) == 0);
    check("exited-how-ruim-falha", !S.notify_exited(10006, 2, 0) && S.table().running(10006) && recv_sp(c, &r) == 0);
    check("exited-ok", S.notify_exited(10006, kSpSignal, 9) && recv_sp(c, &r) == 1 && r.type == kSpExited && r.uid == 10006 && r.how == kSpSignal && r.value == 9);
    check("exited-libera-uid", !S.table().running(10006) && S.table().count() == 0);
    check("exited-duas-vezes-falha", !S.notify_exited(10006, kSpExit, 0));
    check("spawn-depois-do-exited", rt(S, c, mk(kSpSpawn, 10006), &r) && r.code == kSpOk);
    check("exited-valor-grande", S.notify_exited(10006, kSpExit, 0xFFFFFFFFu) && recv_sp(c, &r) == 1 && r.value == 0xFFFFFFFFu && r.how == kSpExit);
    // sem appsd conectado o uid e liberado mesmo assim, mas nao ha a quem avisar
    (void)rt(S, c, mk(kSpSpawn, 10008), &r);
    close(c);
    S.poll(0);
    check("desconectou", !S.connected());
    check("apps-continuam-rodando", S.table().running(10008));
    check("exited-sem-appsd-libera-mas-falha", !S.notify_exited(10008, kSpExit, 0) && !S.table().running(10008));
}

static void test_access() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    g_uid = 10000;
    check("uid-de-app-recusado", connect_client(S) < 0 && !S.connected());
    g_uid = 1001;
    check("uid-de-outro-sistema-recusado", connect_client(S) < 0 && !S.connected());
    g_uid = 0;
    check("root-recusado", connect_client(S) < 0);
    g_uid = 1002;
    const int c = connect_client(S);
    check("appsd-entra", c >= 0 && S.connected());
    check("segunda-conexao-recusada", connect_client(S) < 0 && S.connected());
    SpMsg r;
    check("primeira-continua", rt(S, c, mk(kSpSpawn, 10000), &r) && r.code == kSpOk);
    close(c);
    S.poll(0);
    check("depois-que-sai-outro-entra", !S.connected() && ([&] { const int d = connect_client(S); const bool ok = d >= 0 && rt(S, d, mk(kSpSpawn, 10001), &r) && r.code == kSpOk; if (d >= 0) close(d); return ok; })());
    check("add-client-fd-ruim", !S.add_client(-1));
    // uid_fn que falha
    S.poll(0);
    struct F { static bool bad(int, void*, uint32_t*) { return false; } };
    S.set_uid_fn(F::bad, nullptr);
    check("uid-fn-falha-recusa", connect_client(S) < 0);
    S.set_uid_fn(uid_tbl, nullptr);
    check("listen-uid-de-app-recusado", !S.listen_on("/tmp/x-spawnd-nunca", 10000));
    check("listen-uid-maximo-recusado", !S.listen_on("/tmp/x-spawnd-nunca", 0xFFFFFFFFu));
    char longp[300];
    memset(longp, 'a', sizeof longp);
    longp[0] = '/';
    longp[sizeof longp - 1] = 0;
    check("listen-caminho-longo-recusado", !S.listen_on(longp, 1002));
}

static void test_bad_input() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    auto fresh = [&]() { return connect_client(S); };
    auto dropped = [&](int c) { S.poll(0); SpMsg r; const bool d = !S.connected() && recv_sp(c, &r) == -1; close(c); return d; };
    uint8_t b[kSpMaxSize];
    size_t n = 0;
    SpMsg m = mk(kSpSpawn, 10000);
    (void)sp_encode(m, SpDir::ToServer, b, sizeof b, &n);
    int c = fresh();
    check("curta-derruba", raw(S, c, b, 4) && dropped(c));
    c = fresh();
    check("truncada-derruba", raw(S, c, b, n - 1) && dropped(c));
    c = fresh();
    uint8_t big[kSpMaxSize + 1];
    memset(big, 0, sizeof big);
    memcpy(big, b, n);
    check("comprida-derruba", raw(S, c, big, n + 1) && dropped(c));
    c = fresh();
    uint8_t huge[200];
    memset(huge, 0, sizeof huge);
    memcpy(huge, b, n);
    check("enorme-derruba", raw(S, c, huge, sizeof huge) && dropped(c));
    c = fresh();
    uint8_t exact[kSpMaxSize + 1];
    memset(exact, 0, sizeof exact);
    check("tamanho-max-mais-1-derruba", raw(S, c, exact, sizeof exact) && dropped(c));
    c = fresh();
    uint8_t t[kSpMaxSize];
    memcpy(t, b, n);
    t[0] = 77;
    check("tipo-desconhecido-derruba", raw(S, c, t, n) && dropped(c));
    c = fresh();
    SpMsg res = mk(kSpResult, 10000);
    uint8_t rb[kSpMaxSize];
    size_t rn = 0;
    (void)sp_encode(res, SpDir::ToClient, rb, sizeof rb, &rn);
    check("resposta-vinda-do-cliente-derruba", raw(S, c, rb, rn) && dropped(c));
    c = fresh();
    SpMsg ex = mk(kSpExited, 10000);
    (void)sp_encode(ex, SpDir::ToClient, rb, sizeof rb, &rn);
    check("exited-vindo-do-cliente-derruba", raw(S, c, rb, rn) && dropped(c));
    c = fresh();
    uint8_t st[kSpMaxSize];
    size_t sn = 0;
    (void)sp_encode(mk(kSpSetState, 10000, 1), SpDir::ToServer, st, sizeof st, &sn);
    st[kSpHeader + 4] = 5;  // estado invalido
    check("estado-invalido-derruba", raw(S, c, st, sn) && dropped(c));
    c = fresh();
    check("vazia-derruba", raw(S, c, b, 0) && dropped(c));
    check("nada-chegou-ao-backend", BE.n_spawn == 0 && BE.n_kill == 0 && BE.n_state == 0);

    // descritor anexado: derruba e fecha o descritor
    const int before = nfd();
    for (int i = 0; i < 20; i++) {
        c = fresh();
        const int dn = open("/dev/null", O_RDONLY | O_CLOEXEC);
        union { char buf[CMSG_SPACE(sizeof(int))]; struct cmsghdr a; } cm;
        memset(&cm, 0, sizeof cm);
        struct iovec iov = {b, n};
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = cm.buf;
        mh.msg_controllen = sizeof cm.buf;
        struct cmsghdr* ch = CMSG_FIRSTHDR(&mh);
        ch->cmsg_level = SOL_SOCKET;
        ch->cmsg_type = SCM_RIGHTS;
        ch->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(ch), &dn, sizeof dn);
        (void)sendmsg(c, &mh, MSG_NOSIGNAL);
        close(dn);
        S.poll(0);
        if (i == 0) check("com-descritor-derruba", !S.connected() && BE.n_spawn == 0);
        close(c);
    }
    check("descritor-anexado-nao-vaza", nfd() == before);

    // depois de tudo isso o servidor aceita um appsd bom
    c = fresh();
    SpMsg r;
    check("servidor-continua-bom", c >= 0 && rt(S, c, mk(kSpSpawn, 10000), &r) && r.code == kSpOk);
    close(c);
}

static void test_pipeline() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    const int c = connect_client(S);
    int sent = 0;
    for (uint32_t u = 10000; u < 10008; u++) sent += send_sp(c, mk(kSpSpawn, u)) ? 1 : 0;
    S.poll(0);
    SpMsg r;
    int got = 0;
    bool order = true;
    while (recv_sp(c, &r) == 1) {
        order = order && r.uid == 10000 + uint32_t(got) && r.code == kSpOk;
        got++;
    }
    check("pipeline-8-respostas-em-ordem", sent == 8 && got == 8 && order && S.table().count() == 8);
    close(c);

    // mais mensagens que o limite por evento: o resto fica para o proximo poll.
    // Depende da fila do socket do kernel (net.unix.max_dgram_qlen); se ela for
    // menor que o limite, o teste e pulado.
    BE.reset();
    SpawnServer S2(&BE);
    S2.set_uid_fn(uid_tbl, nullptr);
    const int d = connect_client(S2);
    SpMsg r2;
    (void)rt(S2, d, mk(kSpSpawn, 10000), &r2);
    int sent2 = 0;
    for (uint32_t i = 0; i < kSpRecvPerEvent + 10; i++) sent2 += send_sp(d, mk(kSpSetState, 10000, i % 2)) ? 1 : 0;
    if (sent2 <= int(kSpRecvPerEvent)) {
        printf("pulado limite-por-evento (fila do socket aceitou so %d mensagens)\n", sent2);
    } else {
        S2.poll(0);
        check("limite-por-evento-64", BE.n_state == int(kSpRecvPerEvent) && S2.connected());
        S2.poll(0);
        check("resto-no-proximo-poll", BE.n_state == sent2 && S2.connected());
    }
    close(d);
}

static void test_leaks() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    const int before = nfd();
    SpMsg r;
    for (int i = 0; i < 300; i++) {
        const int c = connect_client(S);
        if (c < 0) { check("vazamento-conecta", false); break; }
        (void)rt(S, c, mk(kSpSpawn, 10000 + uint32_t(i % 16)), &r);
        if (i % 3 == 0) { uint8_t junk[3] = {1, 2, 3}; (void)raw(S, c, junk, 3); }
        close(c);
        S.poll(0);
        g_uid = i % 2 ? 1002 : 7;
        const int bad = connect_client(S);  // uid 7: recusado; uid 1002: entra e sai
        if (bad >= 0) close(bad);
        S.poll(0);
        g_uid = 1002;
    }
    check("sem-vazamento-de-descritor", nfd() == before);
}

// ---- modelo: operacoes aleatorias contra uma tabela simples -----------------
static void test_model() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    int c = connect_client(S);
    const uint32_t uids[] = {0, 9999, 10000, 10001, 10005, 10015, 10016, 19999, 20000, 0xFFFFFFFFu};
    bool run[16] = {};
    bool inst[16];
    bool fail[16];
    int nrun = 0, bad = 0, nk = 0, ns = 0;
    for (int i = 0; i < 16; i++) { inst[i] = rnd() % 4 != 0; fail[i] = rnd() % 5 == 0; BE.inst[i] = inst[i]; BE.spawn_code[i] = fail[i] ? kSpFailed : kSpOk; }
    for (int it = 0; it < 6000; it++) {
        const uint32_t u = uids[rnd() % (sizeof uids / sizeof uids[0])];
        const bool mine = u >= 10000 && u < 10016;
        const int ix = mine ? int(u - 10000) : -1;
        const uint32_t op = rnd() % 4;
        SpMsg r;
        if (op == 0) {
            uint32_t want;
            if (u < 10000 || u > 19999) want = kSpBadUid;
            else if (!mine) want = kSpOk;  // fora do backend falso: nao testado aqui
            else if (!inst[ix]) want = kSpNotInstalled;
            else if (run[ix]) want = kSpRunning;
            else want = fail[ix] ? kSpFailed : kSpOk;
            if (u >= 10000 && u <= 19999 && !mine) continue;
            if (!rt(S, c, mk(kSpSpawn, u), &r) || r.code != want || r.uid != u) bad++;
            if (want == kSpOk && mine) { run[ix] = true; nrun++; }
        } else if (op == 1) {
            const int k0 = BE.n_kill;
            (void)send_sp(c, mk(kSpKill, u));
            S.poll(0);
            const bool exp = mine && run[ix];
            if (exp) nk++;
            if (BE.n_kill != k0 + (exp ? 1 : 0) || BE.n_kill != nk) bad++;
        } else if (op == 2) {
            const int s0 = BE.n_state;
            const uint32_t st = rnd() % 2;
            (void)send_sp(c, mk(kSpSetState, u, st));
            S.poll(0);
            const bool exp = mine && run[ix];
            if (exp) ns++;
            if (BE.n_state != s0 + (exp ? 1 : 0) || BE.n_state != ns) bad++;
            if (exp && (BE.last_state_uid != u || BE.last_state != st)) bad++;
        } else {
            const uint32_t how = rnd() % 2, val = uint32_t(rnd());
            const bool ok = S.notify_exited(u, how, val);
            const bool exp = mine && run[ix];
            if (ok != exp) bad++;
            if (exp) {
                run[ix] = false;
                nrun--;
                if (recv_sp(c, &r) != 1 || r.type != kSpExited || r.uid != u || r.how != how || r.value != val) bad++;
            }
        }
        if (int(S.table().count()) != nrun) bad++;
        if (!S.connected()) { bad++; break; }
    }
    check("modelo-6000-operacoes", bad == 0);
    check("modelo-sem-consulta-fora-da-faixa", !BE.out_of_range_query);
    close(c);
}

// ---- fuzzer: lixo no canal nunca derruba o servidor -------------------------
static void test_fuzz() {
    BE.reset();
    SpawnServer S(&BE);
    S.set_uid_fn(uid_tbl, nullptr);
    const int before = nfd();
    int c = connect_client(S);
    int reconnects = 0;
    for (int it = 0; it < 20000; it++) {
        uint8_t b[96];
        size_t n = rnd() % 80;
        for (size_t i = 0; i < n; i++) b[i] = uint8_t(rnd());
        if (rnd() % 2 && n >= 8) {  // cabecalho quase certo
            const uint32_t types[] = {1, 2, 3, 101, 102, 0, 4};
            const uint32_t t = types[rnd() % 7];
            for (int k = 0; k < 4; k++) b[k] = uint8_t(t >> (8 * k));
            const uint32_t sz = uint32_t(sp_msg_size(t, SpDir::ToServer));
            if (sz && rnd() % 3) { n = sz; for (int k = 0; k < 4; k++) b[4 + k] = uint8_t(sz >> (8 * k)); if (n >= 12) { b[8] = uint8_t(rnd() % 256); b[9] = uint8_t(39 + rnd() % 2); b[10] = 0; b[11] = 0; } }
        }
        if (c < 0 || send(c, b, n, MSG_NOSIGNAL | MSG_DONTWAIT) < 0) {
            if (c >= 0) close(c);
            c = connect_client(S);
            reconnects++;
            if (c < 0) { S.poll(0); c = connect_client(S); }
            continue;
        }
        S.poll(0);
        uint8_t sink[128];
        while (recv(c, sink, sizeof sink, MSG_DONTWAIT) > 0) {}
        if (!S.connected()) {
            close(c);
            c = connect_client(S);
            reconnects++;
        }
    }
    if (c >= 0) close(c);
    S.poll(0);
    check("fuzz-20000-mensagens-sem-queda", true);
    check("fuzz-reconectou", reconnects > 0);
    check("fuzz-sem-vazamento", nfd() == before);
}

// ---- socket de verdade -------------------------------------------------------
static void test_real_socket() {
    const char* base = getenv("TMPDIR");
    char dir[256];
    snprintf(dir, sizeof dir, "%s/spawnd-test-XXXXXX", base && *base ? base : "/tmp");
    if (!mkdtemp(dir)) { printf("pulado socket-real (sem pasta temporaria)\n"); return; }
    char path[300];
    snprintf(path, sizeof path, "%s/spawnd.sock", dir);
    const uid_t me = getuid();
    bool ran = false;
    BE.reset();
    {
        SpawnServer S(&BE);
        // uid de app nao pode ser o appsd; o teste real usa o proprio uid se for de sistema
        if (me >= kSpSystemUidLimit) {
            printf("pulado socket-real (uid %u nao e de sistema)\n", unsigned(me));
        } else if (!S.listen_on(path, me)) {
            printf("pulado socket-real (sem socket unix neste ambiente)\n");
        } else {
            ran = true;
            struct stat st;
            check("real-socket-existe-modo-0666", stat(path, &st) == 0 && S_ISSOCK(st.st_mode) && (st.st_mode & 0777) == 0666);
            auto conn = [&]() {
                const int c = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
                struct sockaddr_un sa;
                memset(&sa, 0, sizeof sa);
                sa.sun_family = AF_UNIX;
                memcpy(sa.sun_path, path, strlen(path));
                if (c < 0 || connect(c, (struct sockaddr*)&sa, sizeof sa) != 0) { if (c >= 0) close(c); return -1; }
                return c;
            };
            const int c = conn();
            check("real-conecta", c >= 0);
            S.poll(100);
            check("real-appsd-aceito", S.connected());
            SpMsg r;
            check("real-spawn", rt(S, c, mk(kSpSpawn, 10000), &r) && r.code == kSpOk && S.table().running(10000));
            const int c2 = conn();
            S.poll(100);
            SpMsg r2;
            check("real-segunda-conexao-fechada", c2 >= 0 && recv_sp(c2, &r2) == -1 && S.connected());
            check("real-primeira-segue", rt(S, c, mk(kSpSpawn, 10001), &r) && r.code == kSpOk);
            close(c);
            if (c2 >= 0) close(c2);
            S.poll(100);
            check("real-fechou", !S.connected());
            check("real-reabre-listen", S.listen_on(path, me) && stat(path, &st) == 0);
            // appsd de outro uid: so e possivel provar se nao formos esse uid
            SpawnServer S3(&BE);
            check("real-listen-outro-uid", S3.listen_on(path, me == 1 ? 2 : 1));
            const int c3 = conn();
            S3.poll(100);
            SpMsg r3;
            check("real-outro-uid-recusado-sem-resposta", c3 >= 0 && !S3.connected() && recv_sp(c3, &r3) == -1);
            if (c3 >= 0) close(c3);
            S3.shutdown();
        }
    }
    if (ran) check("real-shutdown-apaga-socket", ([&] { struct stat st; return stat(path, &st) != 0; })());
    (void)unlink(path);
    (void)rmdir(dir);
}

int main() {
    test_spawn_paths();
    test_kill_state();
    test_live();
    test_live_overflow();
    test_exited();
    test_access();
    test_bad_input();
    test_pipeline();
    test_leaks();
    test_model();
    test_fuzz();
    test_real_socket();
    printf("%s\n", failures ? "FALHOU" : "tudo certo");
    return failures ? 1 : 0;
}
