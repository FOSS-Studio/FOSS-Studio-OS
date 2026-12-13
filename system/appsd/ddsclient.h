// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O lado do appsd no canal de controle do DDS (docs/protocolo-dds.md, "Canal de controle"):
// uma conexao SOCK_SEQPACKET nao bloqueante em /dev/socket/dds-ctl. Mesmas regras do
// SpawnClient: sem fila de saida (se o envio falha a conexao fecha e quem chama reconecta),
// descritor anexado ou mensagem invalida do DDS tambem fecha. O formato vem de ../dds/msg.h,
// o mesmo codigo do DDS, para os dois lados nunca divergirem.
#pragma once
#include "plan.h"
#include "../dds/msg.h"

class DdsClient {
public:
    DdsClient() : fd_(-1) {}
    ~DdsClient() { close_fd(); }
    DdsClient(const DdsClient&) = delete;
    DdsClient& operator=(const DdsClient&) = delete;

    // Conecta em path. false se o DDS nao esta la (ainda) ou recusou. Ja conectado: true.
    bool connect_to(const char* path);
    bool connected() const { return fd_ >= 0; }
    int fd() const { return fd_; }
    void close_fd();

    // Envia os comandos do plano. Um comando so vai solto; dois ou mais vao entre CTL_BEGIN e
    // CTL_END, para a troca cair num quadro so. p.n == 0 nao envia nada e devolve true.
    // false se nao ha conexao ou algum envio falhou (a conexao fecha; o DDS descarta a
    // transacao incompleta quando o canal cai).
    bool send_plan(const PlanOut& p);

    typedef void (*MsgFn)(void* ctx, const Msg& m);
    // Le o que chegou (ate 64 mensagens) e chama fn para cada uma valida (DDS -> appsd).
    // false = a conexao caiu ou chegou lixo (ja fechada). fn pode fechar a conexao
    // (send_plan que falha): a leitura para.
    bool read_all(MsgFn fn, void* ctx);

private:
    bool send_msg(const Msg& m);
    int fd_;
};
