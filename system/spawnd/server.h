// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Canal entre o appsd e o spawnd: socket SOCK_SEQPACKET, so o uid do appsd entra
// (SO_PEERCRED). As regras sao as de appspawn.h; tudo que toca o sistema (registro,
// fork, cgroup, Landlock, exec) fica atras de SpawnBackend. Ver docs/appsd.md.
#pragma once
#include <signal.h>
#include "appspawn.h"

// Devolve o uid do outro lado de fd. Producao: SO_PEERCRED. Os testes trocam.
typedef bool (*SpUidFn)(int fd, void* ctx, uint32_t* uid);
bool sp_peercred_uid(int fd, void* ctx, uint32_t* uid);

constexpr uint32_t kSpDefaultAppsdUid = 1002;  // [D] igual a etc/uids
constexpr uint32_t kSpSystemUidLimit = 10000;  // uid de sistema < 10000
constexpr uint32_t kSpRecvPerEvent = 64;       // mensagens lidas por evento

class SpawnBackend {
public:
    virtual ~SpawnBackend() {}
    // O app esta instalado? So e chamado para uid de 10000 a 19999.
    virtual bool installed(uint32_t uid) = 0;
    // Cria o processo. Devolve kSpOk so depois do exec; qualquer outro valor
    // vira kSpFailed na resposta.
    virtual uint32_t spawn(uint32_t uid) = 0;
    // Mata o app (cgroup.kill). Sem resposta: o fim vem em notify_exited.
    virtual void kill_app(uint32_t uid) = 0;
    // Troca o estado (primeiro/segundo plano) de um app que esta rodando.
    virtual void set_state(uint32_t uid, uint32_t state) = 0;
};

class SpawnServer {
public:
    explicit SpawnServer(SpawnBackend* be);
    ~SpawnServer();
    SpawnServer(const SpawnServer&) = delete;
    SpawnServer& operator=(const SpawnServer&) = delete;

    void set_uid_fn(SpUidFn f, void* ctx) { uidfn_ = f; uidctx_ = ctx; }

    // Socket em path, modo 0666 (quem entra e decidido pelo SO_PEERCRED).
    // appsd_uid precisa ser de sistema (< 10000). false se recusar ou falhar.
    bool listen_on(const char* path, uint32_t appsd_uid = kSpDefaultAppsdUid);
    // Assume a posse de fd (fecha se recusar). Entra so o uid do appsd e so uma
    // conexao por vez; outra e fechada sem resposta.
    bool add_client(int fd);
    // Atende eventos por ate timeout_ms. Devolve quantos eventos tratou.
    // mask != nullptr: epoll_pwait, que troca a mascara de sinais so durante a espera (sem corrida
    // entre olhar a bandeira de parada e dormir).
    int poll(int timeout_ms, const sigset_t* mask = nullptr);
    // O app terminou: libera o uid e manda EXITED ao appsd. false se o app nao
    // estava rodando, se how for invalido ou se nao ha appsd conectado.
    bool notify_exited(uint32_t uid, uint32_t how, uint32_t value);
    void shutdown();

    bool connected() const { return fd_ >= 0; }
    const RunTable& table() const { return table_; }

private:
    bool open_listener(const char* path);
    void accept_all();
    void read_client();
    bool handle(const SpMsg& m);
    bool send_msg(const SpMsg& m);
    void drop_client();
    void send_live();

    SpawnBackend* be_;
    RunTable table_;
    SpUidFn uidfn_;
    void* uidctx_;
    uint32_t appsd_uid_;
    int ep_;
    int listen_;
    int fd_;
    char path_[108];
};
