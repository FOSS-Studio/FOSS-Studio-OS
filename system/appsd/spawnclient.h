// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O lado do appsd no canal com o spawnd (docs/appsd.md, "Canal do appsd com o spawnd"):
// uma conexao SOCK_SEQPACKET nao bloqueante. Sem fila de saida: se o envio falhar a
// conexao e fechada (o spawnd faz o mesmo com um appsd que nao le) e quem chama
// reconecta. Mensagem invalida do spawnd tambem fecha a conexao.
#pragma once
#include "../spawnd/msg.h"

class SpawnClient {
public:
    SpawnClient() : fd_(-1) {}
    ~SpawnClient() { close_fd(); }
    SpawnClient(const SpawnClient&) = delete;
    SpawnClient& operator=(const SpawnClient&) = delete;

    // Conecta em path. false se o spawnd nao esta la (ainda). Ja conectado: true.
    bool connect_to(const char* path);
    bool connected() const { return fd_ >= 0; }
    int fd() const { return fd_; }
    void close_fd();

    // Envia (ToServer). false se nao ha conexao ou o envio falhou (a conexao fecha).
    bool send(const SpMsg& m);

    typedef void (*MsgFn)(void* ctx, const SpMsg& m);
    // Le o que chegou (ate 64 mensagens) e chama fn para cada uma valida (ToClient).
    // false = a conexao caiu ou chegou lixo (ja fechada).
    bool read_all(MsgFn fn, void* ctx);

private:
    int fd_;
};
