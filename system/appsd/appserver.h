// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O socket do appsd (docs/appsd.md, "Canal entre os apps e o appsd"): SOCK_SEQPACKET em
// /dev/socket/appsd, modo 0666; quem fala e identificado pelo SO_PEERCRED (o cliente nunca
// diz o uid). Cada conexao recebe um ConnId novo que nunca se repete, para um pedido que
// espera nao receber a resposta de outro cliente que herdou o mesmo descritor.
// Sem fila de saida: cliente que nao le perde a conexao. Mensagem invalida, com descritor
// anexado ou de tipo errado derruba so aquela conexao.
#pragma once
#include "core.h"

constexpr uint32_t kServerMaxClients = 48;  // igual ao DDS [P]
constexpr uint32_t kServerRecvPerEvent = 64;

typedef bool (*PeerUidFn)(int fd, void* ctx, uint32_t* uid);
bool peercred_uid(int fd, void* ctx, uint32_t* uid);

class AppHandler {
public:
    virtual ~AppHandler() {}
    virtual void message(ConnId c, uint32_t peer_uid, const BgMsg& m) = 0;
    virtual void gone(ConnId c) = 0;  // conexao fechada, por qualquer motivo
};

class AppServer {
public:
    explicit AppServer(AppHandler* h);
    ~AppServer();
    AppServer(const AppServer&) = delete;
    AppServer& operator=(const AppServer&) = delete;

    void set_uid_fn(PeerUidFn f, void* ctx) { uidfn_ = f; uidctx_ = ctx; }

    bool listen_on(const char* path);
    // Assume a posse de fd (fecha se recusar: cheio ou sem uid). true se aceitou.
    bool add_client(int fd);
    // Atende eventos por ate timeout_ms. Devolve quantos tratou.
    int poll(int timeout_ms);
    // Para ser vigiado por um epoll de fora: fica legivel quando ha o que atender.
    int epoll_fd() const { return ep_; }

    bool send(ConnId c, const BgMsg& m);  // false se a conexao nao existe ou o envio falhou (fecha)
    void drop(ConnId c);                  // fecha ao fim do evento atual; depois chama gone
    void shutdown();

    uint32_t clients() const { return n_; }

private:
    struct Client {
        int fd;
        ConnId id;
        uint32_t uid;
        bool dead;
    };
    int slot_of(ConnId c) const;
    void accept_all();
    void read_client(int slot);
    void sweep();

    AppHandler* h_;
    PeerUidFn uidfn_;
    void* uidctx_;
    int ep_;
    int listen_;
    char path_[108];
    Client cl_[kServerMaxClients];
    uint32_t n_;
    ConnId next_id_;
};
