// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// appctl.h: o cliente roda num processo filho (fork) contra um AppServer de verdade neste processo.
#include "appctl.h"
#include "appserver.h"

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

static int failures = 0;
static void check(const char* name, bool cond) {
    if (cond) printf("ok %s\n", name);
    else { printf("FALHOU %s\n", name); failures++; }
}

enum Mode { Reply, Silent, Drop, WrongUid, WrongType };
struct H : AppHandler {
    AppServer* srv = nullptr;
    Mode mode = Reply;
    uint32_t code = kOpenOk;
    std::vector<BgMsg> got;
    std::vector<uint32_t> peers;
    void message(ConnId c, uint32_t peer, const BgMsg& m) override {
        got.push_back(m);
        peers.push_back(peer);
        BgMsg r;
        memset(&r, 0, sizeof r);
        r.type = kBgOpenResult;
        r.uid = m.uid;
        r.code = code;
        if (mode == Drop) srv->drop(c);
        else if (mode == WrongUid) { r.uid = m.uid + 1; srv->send(c, r); }
        else if (mode == WrongType) { r.type = kBgResult; srv->send(c, r); }
        else if (mode == Reply) srv->send(c, r);
    }
    void gone(ConnId) override {}
};

struct Out { int code; std::string out, err; };

static std::string slurp(int fd) {
    std::string s;
    char b[256];
    ssize_t n;
    while ((n = read(fd, b, sizeof b)) > 0) s.append(b, size_t(n));
    return s;
}

// Roda appctl_run no filho com os argumentos dados e serve o AppServer ate o filho sair.
static Out run(AppServer* srv, std::vector<std::string> args, int timeout_ms = 2000) {
    int po[2], pe[2];
    (void)!pipe(po);
    (void)!pipe(pe);
    const pid_t pid = fork();
    if (pid == 0) {
        close(po[0]);
        close(pe[0]);
        std::vector<char*> av;
        for (auto& a : args) av.push_back(const_cast<char*>(a.c_str()));
        av.push_back(nullptr);
        _exit(appctl_run(int(args.size()), av.data(), po[1], pe[1], timeout_ms));
    }
    close(po[1]);
    close(pe[1]);
    int st = 0;
    for (int i = 0; i < 2000; i++) {
        if (srv) srv->poll(5);
        else usleep(5000);
        if (waitpid(pid, &st, WNOHANG) == pid) break;
        if (i == 1999) { if (pid > 1) kill(pid, SIGKILL); waitpid(pid, &st, 0); }
    }
    Out o;
    o.code = WIFEXITED(st) ? WEXITSTATUS(st) : 99;
    o.out = slurp(po[0]);
    o.err = slurp(pe[0]);
    close(po[0]);
    close(pe[0]);
    return o;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    const char* t = getenv("TMPDIR");
    char dir[256];
    snprintf(dir, sizeof dir, "%s/appsd-ac-XXXXXX", t && *t ? t : "/tmp");
    if (!mkdtemp(dir)) { check("pasta-temporaria", false); return 1; }
    const std::string path = std::string(dir) + "/appsd";

    check("nomes-dos-codigos", strstr(appctl_code_name(kOpenOk), "aberto") && strstr(appctl_code_name(kOpenDenied), "negado") &&
                                   strstr(appctl_code_name(kOpenBadUid), "faixa") && strstr(appctl_code_name(kOpenNotInstalled), "instalado") &&
                                   strstr(appctl_code_name(kOpenFailed), "nao foi criado") && !strcmp(appctl_code_name(99), "desconhecido"));

    // uso
    Out o = run(nullptr, {"appctl"});
    check("sem-args-uso", o.code == kAppctlUsage && o.err.find("uso:") == 0 && o.out.empty());
    check("comando-desconhecido", run(nullptr, {"appctl", "close", "10000"}).code == kAppctlUsage);
    check("uid-faltando", run(nullptr, {"appctl", "open"}).code == kAppctlUsage);
    check("arg-sobrando", run(nullptr, {"appctl", "open", "10000", "x"}).code == kAppctlUsage);
    check("uid-com-letra", run(nullptr, {"appctl", "open", "10a"}).code == kAppctlUsage);
    check("uid-negativo", run(nullptr, {"appctl", "open", "-1"}).code == kAppctlUsage);
    check("uid-vazio", run(nullptr, {"appctl", "open", ""}).code == kAppctlUsage);
    check("uid-grande-demais", run(nullptr, {"appctl", "open", "4294967296"}).code == kAppctlUsage);
    check("s-sem-valor", run(nullptr, {"appctl", "-s", "open", "10000"}).code == kAppctlUsage);
    check("socket-vazio", run(nullptr, {"appctl", "-s", "", "open", "10000"}).code == kAppctlUsage);
    check("socket-longo-demais", run(nullptr, {"appctl", "-s", std::string(200, 'a'), "open", "10000"}).code == kAppctlUsage);

    // sem appsd
    o = run(nullptr, {"appctl", "-s", path, "open", "10000"});
    check("sem-appsd-nao-conecta", o.code == kAppctlNoLink && o.err.find("nao conectou") != std::string::npos);

    H h;
    AppServer srv(&h);
    h.srv = &srv;
    check("escuta", srv.listen_on(path.c_str()));

    o = run(&srv, {"appctl", "-s", path, "open", "10000"});
    check("aberto-sai-0", o.code == kAppctlOk && o.out == "uid 10000: aberto\n" && o.err.empty());
    check("pedido-chegou-certo", h.got.size() == 1 && h.got[0].type == kBgOpen && h.got[0].uid == 10000 && h.peers[0] == uint32_t(geteuid()));

    o = run(&srv, {"appctl", "-s", path, "open", "19999"});
    check("uid-maximo-vai-como-esta", o.code == kAppctlOk && h.got.back().uid == 19999);

    const uint32_t codes[] = {kOpenDenied, kOpenBadUid, kOpenNotInstalled, kOpenFailed};
    bool all = true;
    for (uint32_t c : codes) {
        h.code = c;
        o = run(&srv, {"appctl", "-s", path, "open", "10001"});
        all = all && o.code == kAppctlRefused && o.out.empty() && o.err.find(appctl_code_name(c)) != std::string::npos && o.err.find("uid 10001") == 0;
    }
    check("recusado-sai-1-e-fala-o-motivo", all);

    // uid fora da faixa e repassado: quem decide e o appsd
    h.code = kOpenBadUid;
    o = run(&srv, {"appctl", "-s", path, "open", "5"});
    check("uid-5-vai-ao-appsd", o.code == kAppctlRefused && h.got.back().uid == 5);
    h.code = kOpenOk;

    h.mode = Drop;
    o = run(&srv, {"appctl", "-s", path, "open", "10000"});
    check("appsd-derruba-sai-3", o.code == kAppctlNoLink && o.out.empty() && o.err.find("fechou a conexao sem responder") != std::string::npos);
    h.mode = WrongUid;
    o = run(&srv, {"appctl", "-s", path, "open", "10000"});
    check("resposta-de-outro-uid-sai-3", o.code == kAppctlNoLink && o.out.empty() && o.err.find("outro pedido (tipo 102, uid 10001)") != std::string::npos);
    h.mode = WrongType;
    o = run(&srv, {"appctl", "-s", path, "open", "10000"});
    check("resposta-que-nao-codifica-sai-3", o.code == kAppctlNoLink && o.out.empty() && o.err.find("nao respondeu a tempo") != std::string::npos);
    o = run(&srv, {"appctl", "-s", path, "open", "0"});  // BG_RESULT tem uid 0: so o tipo o denuncia
    check("resposta-de-outro-tipo-com-uid-igual-sai-3", o.code == kAppctlNoLink && o.out.empty());
    h.mode = Silent;
    o = run(&srv, {"appctl", "-s", path, "open", "10000"}, 200);
    check("sem-resposta-vence-o-prazo", o.code == kAppctlNoLink && o.err.find("a tempo") != std::string::npos);

    srv.shutdown();
    rmdir(dir);
    if (failures) printf("%d FALHOU\n", failures);
    return failures ? 1 : 0;
}
