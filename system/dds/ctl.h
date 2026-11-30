// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Canal de controle do DDS (dds-ctl): o appsd manda BACKGROUND/FOREGROUND, com
// transacao opcional (CTL_BEGIN ... CTL_END) para a troca de apps cair num quadro
// so. Sem sockets: o Server entrega as mensagens ja decodificadas. Fatia 3b.
#pragma once
#include "core.h"

class CtlLogic {
public:
    explicit CtlLogic(Core& core) : core_(core), in_txn_(false), n_(0) {}

    // Trata uma mensagem appsd->DDS ja validada por msg_decode(Chan::Ctl).
    // Fora de transacao o comando roda na hora; dentro, fica retido ate o CTL_END
    // e entao roda todo, na ordem, antes de o chamador voltar ao laco (nenhuma
    // apresentacao acontece no meio). Janela que nao existe mais e ignorada
    // (corrida normal entre o appsd e o fim do app).
    // false = violacao do protocolo (BEGIN aninhado, END sem BEGIN, transacao
    // maior que kCtlTxnMax, tipo que nao e comando): o chamador derruba o canal e
    // nada da transacao em curso e executado.
    bool on_message(const Msg& m, uint64_t now_ns);

    void reset() { in_txn_ = false; n_ = 0; }
    bool in_txn() const { return in_txn_; }
    uint32_t held() const { return n_; }

private:
    void run(const Msg& m, uint64_t now_ns);

    Core& core_;
    bool in_txn_;
    uint32_t n_;
    Msg q_[kCtlTxnMax];
};
