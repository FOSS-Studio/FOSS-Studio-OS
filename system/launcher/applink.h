// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O launcher falando com o appsd: LIST (quais apps existem) e OPEN (abrir um). Ver docs/appsd.md.
// Uma thread so. A lista bloqueia ate timeout_ms POR PERGUNTA; o OPEN so envia, e o resultado
// chega depois por take_open_result (o launcher nao pode congelar ate o app nascer).
#pragma once
#include "../appsd/msg.h"

#include <stddef.h>
#include <stdint.h>

struct AppEntry {
    uint32_t uid;
    char name[kBgNameField];
};

constexpr size_t kMaxApps = 256;

enum LinkError { kLinkOk = 0, kLinkClosed = -1, kLinkTimeout = -2, kLinkProtocol = -3 };

class AppsdLink {
public:
    AppsdLink();
    ~AppsdLink();
    AppsdLink(const AppsdLink&) = delete;
    AppsdLink& operator=(const AppsdLink&) = delete;

    bool connect_to(const char* path);
    bool adopt(int fd);  // teste: socketpair; assume a posse
    bool connected() const { return fd_ >= 0; }
    int fd() const { return fd_; }
    void close_link();

    // Percorre a lista (do comeco). Para em cap entradas. *n = quantas leu (so vale se kLinkOk).
    // Erro: a conexao e fechada (exceto kLinkTimeout, que tambem fecha: resposta atrasada
    // misturaria com a proxima pergunta).
    int list(AppEntry* out, size_t cap, size_t* n, int timeout_ms);
    bool send_open(uint32_t uid);
    // Um OPEN_RESULT que ja chegou (sem esperar). true uma vez por resultado.
    bool take_open_result(uint32_t* uid, uint32_t* code);
    // Le o que ja chegou, sem esperar (OPEN_RESULT guardado para take_open_result). false = conexao acabou.
    bool pump();

private:
    int recv_one(BgMsg* m, int timeout_ms);
    void stash(const BgMsg& m);
    int fd_;
    bool have_open_;
    uint32_t open_uid_, open_code_;
};
