// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Plano da troca de primeiro plano (docs/appsd.md, "Primeiro plano e OPEN"). O appsd
// conhece as janelas pelo WINDOW_NEW e pelo WINDOW_GONE do dds-ctl; aqui se decide
// quais comandos BACKGROUND e FOREGROUND mandar. Logica pura, sem socket: quem chama
// codifica os comandos e os envia entre CTL_BEGIN e CTL_END.
#pragma once
#include <stdint.h>

constexpr uint32_t kPlanTxnMax = 16;         // igual a kCtlTxnMax do DDS (teste confere)
constexpr uint32_t kPlanWinsPerUid = 8;      // igual a kMaxWindowsPerUid do DDS
constexpr uint32_t kPlanMaxWindows = 48 * 8; // 48 conexoes x 8 janelas, como o DDS

enum PlanOp : uint8_t { kPlanBackground = 1, kPlanForeground = 2 };
struct PlanCmd {
    uint8_t op;
    uint32_t win;
};
struct PlanOut {
    PlanCmd cmd[kPlanTxnMax];
    uint32_t n;
};

class FgPlan {
public:
    FgPlan();

    uint32_t fg_uid() const { return fg_; }  // 0 = nenhum app em primeiro plano
    uint32_t count() const { return n_; }

    // WINDOW_NEW. Janela de uid de sistema (< 10000) nao entra no plano: n = 0 e
    // true. Janela do app em primeiro plano gera um FOREGROUND (out->n = 1).
    // Janela ja conhecida com o mesmo uid nao muda nada (o appsd que reconecta
    // recebe um WINDOW_NEW por janela existente). false = recusada (tabela cheia
    // ou o uid ja tem kPlanWinsPerUid janelas); o estado nao muda.
    bool window_new(uint32_t win, uint32_t uid, PlanOut* out);

    // WINDOW_GONE. Janela desconhecida e ignorada (corrida normal). Sem comando.
    void window_gone(uint32_t win);

    // OPEN aceito: BACKGROUND para cada janela do app antigo, depois FOREGROUND para
    // cada janela do novo, na ordem em que o appsd as conheceu. Muda fg_uid. Mesmo
    // uid: sem comandos. false = uid fora de 10000 a 19999 ou plano maior que
    // kPlanTxnMax; nada muda e out->n = 0.
    bool switch_to(uint32_t uid, PlanOut* out);

    // O app em primeiro plano morreu: nenhum app em primeiro plano (fg_uid() = 0). As janelas dele saem
    // pelo WINDOW_GONE do DDS. Sem comandos.
    void clear_fg() { fg_ = 0; }

    // Esquece todas as janelas e mantem o app em primeiro plano. Para quando o canal com o
    // DDS cai: ao reconectar o DDS manda um WINDOW_NEW por janela que existe, e as que
    // sumiram nesse meio tempo nao ficam no plano.
    void clear_windows();

    // Janelas conhecidas de um uid.
    uint32_t windows_of(uint32_t uid) const;

private:
    struct W {
        uint32_t win;
        uint32_t uid;
    };
    int find(uint32_t win) const;

    W w_[kPlanMaxWindows];
    uint32_t n_;
    uint32_t fg_;
};
