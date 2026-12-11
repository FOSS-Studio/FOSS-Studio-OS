// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// spawnclient.h contra um "spawnd" de mentira: socket SEQPACKET de verdade numa pasta temporaria.
#include "spawnclient.h"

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
    for (int fd = 0; fd < 256; fd++)
        if (fcntl(fd, F_GETFD) != -1) n++;
    return n;
}

static SpMsg mk(uint32_t type, uint32_t uid) {
    SpMsg m;
    memset(&m, 0, sizeof m);
    m.type = type;
    m.uid = uid;
    return m;
}

struct Got {
    std::vector<SpMsg> v;
};
static void on_msg(void* ctx, const SpMsg& m) { static_cast<Got*>(ctx)->v.push_back(m); }

static int listen_at(const std::string& path) {
    const int fd = socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof sa);
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path.c_str(), path.size());
    unlink(path.c_str());
    if (bind(fd, (struct sockaddr*)&sa, sizeof sa) != 0 || listen(fd, 4) != 0) { close(fd); return -1; }
    return fd;
}
static void raw_send(int fd, const void* p, size_t n) { (void)send(fd, p, n, MSG_NOSIGNAL); }
static void send_srv(int fd, const SpMsg& m) {
    uint8_t b[kSpMaxSize];
    size_t n = 0;
    if (sp_encode(m, SpDir::ToClient, b, sizeof b, &n)) raw_send(fd, b, n);
}

int main() {
    const char* t = getenv("TMPDIR");
    char dir[256];
    snprintf(dir, sizeof dir, "%s/appsd-sc-XXXXXX", t && *t ? t : "/tmp");
    if (!mkdtemp(dir)) { check("pasta-temporaria", false); return 1; }
    const std::string path = std::string(dir) + "/sock";
    const int fds0 = open_fds();

    {
        SpawnClient c;
        check("sem-spawnd-nao-conecta", !c.connect_to(path.c_str()) && !c.connected() && c.fd() == -1);
        check("sem-conexao-nao-envia", !c.send(mk(kSpSpawn, 10000)));
        Got g;
        check("sem-conexao-nao-le", !c.read_all(on_msg, &g) || g.v.empty());
        check("caminho-nulo-e-longo-demais", !c.connect_to(nullptr) && !c.connect_to(std::string(200, 'a').c_str()));
    }

    const int ls = listen_at(path);
    check("escuta", ls >= 0);
    {
        SpawnClient c;
        check("conecta", c.connect_to(path.c_str()) && c.connected());
        const int s = accept(ls, nullptr, nullptr);
        check("aceito", s >= 0);
        check("conectar-de-novo-e-ok", c.connect_to(path.c_str()) && c.connected());

        // envio: o que chega ao outro lado decodifica como ToServer
        check("envia-spawn", c.send(mk(kSpSpawn, 10001)));
        uint8_t b[kSpMaxSize + 8];
        ssize_t n = recv(s, b, sizeof b, MSG_DONTWAIT);
        SpMsg m;
        check("spawn-chega-inteiro", n > 0 && sp_decode(b, size_t(n), 0, SpDir::ToServer, &m) == SpDecodeError::Ok && m.type == kSpSpawn && m.uid == 10001);
        check("nao-envia-mensagem-que-so-o-servidor-manda", !c.send(mk(kSpResult, 10001)) && c.connected() == true);

        // leitura
        Got g;
        check("nada-a-ler", c.read_all(on_msg, &g) && g.v.empty() && c.connected());
        SpMsg r = mk(kSpResult, 10001);
        r.code = kSpOk;
        send_srv(s, r);
        SpMsg e = mk(kSpExited, 10001);
        e.how = kSpSignal;
        e.value = 9;
        send_srv(s, e);
        check("le-duas-em-ordem", c.read_all(on_msg, &g) && g.v.size() == 2 && g.v[0].type == kSpResult && g.v[0].code == kSpOk &&
                                      g.v[1].type == kSpExited && g.v[1].how == kSpSignal && g.v[1].value == 9);

        // lixo derruba a conexao
        const uint8_t junk[3] = {1, 2, 3};
        raw_send(s, junk, sizeof junk);
        Got g2;
        check("lixo-derruba", !c.read_all(on_msg, &g2) && !c.connected() && g2.v.empty());
        close(s);
    }
    {  // mensagem da direcao errada (de appsd para spawnd) tambem e lixo
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        uint8_t b[kSpMaxSize];
        size_t n = 0;
        (void)sp_encode(mk(kSpSpawn, 10000), SpDir::ToServer, b, sizeof b, &n);
        raw_send(s, b, n);
        Got g;
        check("direcao-errada-derruba", !c.read_all(on_msg, &g) && !c.connected() && g.v.empty());
        close(s);
    }
    {  // mensagem boa seguida de lixo: a boa e entregue, depois cai
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        send_srv(s, mk(kSpResult, 10002));
        const uint8_t junk[2] = {9, 9};
        raw_send(s, junk, sizeof junk);
        Got g;
        check("boa-depois-lixo", !c.read_all(on_msg, &g) && g.v.size() == 1 && !c.connected());
        close(s);
    }
    {  // grande demais (truncada)
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        uint8_t big[200];
        memset(big, 0, sizeof big);
        raw_send(s, big, sizeof big);
        Got g;
        check("grande-demais-derruba", !c.read_all(on_msg, &g) && !c.connected());
        close(s);
    }
    {  // descritor anexado: fecha o descritor e derruba
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        int p[2];
        (void)!pipe(p);
        uint8_t b[kSpMaxSize];
        size_t n = 0;
        (void)sp_encode(mk(kSpResult, 10003), SpDir::ToClient, b, sizeof b, &n);
        union { char buf[CMSG_SPACE(sizeof(int))]; struct cmsghdr a; } u;
        struct iovec iov = {b, n};
        struct msghdr mh;
        memset(&mh, 0, sizeof mh);
        mh.msg_iov = &iov;
        mh.msg_iovlen = 1;
        mh.msg_control = u.buf;
        mh.msg_controllen = sizeof u.buf;
        struct cmsghdr* cm = CMSG_FIRSTHDR(&mh);
        cm->cmsg_level = SOL_SOCKET;
        cm->cmsg_type = SCM_RIGHTS;
        cm->cmsg_len = CMSG_LEN(sizeof(int));
        memcpy(CMSG_DATA(cm), &p[0], sizeof(int));
        (void)sendmsg(s, &mh, MSG_NOSIGNAL);
        close(p[0]);  // so o descritor anexado mantem a ponta de leitura viva
        Got g;
        check("fd-anexado-derruba", !c.read_all(on_msg, &g) && !c.connected() && g.v.empty());
        // se o cliente fechou a copia, a escrita no outro lado da pipe da EPIPE
        signal(SIGPIPE, SIG_IGN);
        check("fd-anexado-foi-fechado", write(p[1], "x", 1) < 0 && errno == EPIPE);
        close(p[1]);
        close(s);
    }
    {  // o spawnd fecha: EOF
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        close(s);
        Got g;
        check("eof-derruba", !c.read_all(on_msg, &g) && !c.connected());
        check("depois-de-cair-nao-envia", !c.send(mk(kSpSpawn, 10000)));
        check("reconecta", c.connect_to(path.c_str()) && c.connected());
        const int s2 = accept(ls, nullptr, nullptr);
        close(s2);
    }
    {  // envio com o outro lado fechado fecha a conexao
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        close(s);
        check("envio-sem-ninguem-falha-e-fecha", !c.send(mk(kSpSpawn, 10000)) && !c.connected());
    }
    {  // fila cheia: sem fila de saida, a conexao cai
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        bool fell = false;
        for (int i = 0; i < 100000 && !fell; i++) fell = !c.send(mk(kSpKill, 10000));
        check("fila-cheia-derruba", fell && !c.connected());
        close(s);
    }
    {  // mais de 64 mensagens: le em fatias, nada se perde
        SpawnClient c;
        (void)c.connect_to(path.c_str());
        const int s = accept(ls, nullptr, nullptr);
        for (int i = 0; i < 100; i++) send_srv(s, mk(kSpResult, 10000 + uint32_t(i)));
        Got g;
        check("primeira-fatia-64", c.read_all(on_msg, &g) && g.v.size() == 64 && c.connected());
        check("segunda-fatia-resto", c.read_all(on_msg, &g) && g.v.size() == 100 && g.v[99].uid == 10099);
        close(s);
    }
    close(ls);
    check("sem-vazamento-de-fd", open_fds() == fds0);
    unlink(path.c_str());
    rmdir(dir);
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
