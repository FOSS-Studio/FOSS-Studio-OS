// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O DDS como processo (docs/compositor.md, "O processo"): junta o Server (sockets), o Core, o
// Compositor, a cena e a saida no fb. main.cpp so le os argumentos, instala os sinais e chama dds_run.
//
// Cada turno de step(): espera por evento ou pelo proximo quadro (o que vier primeiro), atende os
// sockets e, se o quadro esta na hora e ha o que mostrar, compoe e copia as areas sujas ao fb.
// Sem nada a fazer (nenhum commit, animacao ou area suja) o processo dorme no epoll.
#pragma once
#include "bootanim.h"
#include "compositor.h"
#include "fbout.h"
#include "mapped_alloc.h"
#include "scene.h"
#include "server.h"

#include <signal.h>

struct DdsConfig {
    const char* socket_path = "/dev/socket/dds";         // apps (modo 0666, identidade pelo SO_PEERCRED)
    const char* ctl_path = "/dev/socket/dds-ctl";        // appsd; nullptr = sem canal de controle
    const char* input_path = nullptr;                    // inputd (ex.: /dev/socket/dds-input); nullptr = sem entrada
    uint32_t appsd_uid = kDefaultAppsdUid;
    uint32_t inputd_uid = kDefaultInputdUid;
    FbInfo fb{};                                         // tela ja aberta (mem, formato, tamanho)
    bool (*flush)(void*, const Rect*, uint32_t) = nullptr;  // saida que precisa de aviso (DRM); nullptr = fbdev
    void* flush_ctx = nullptr;
    SceneRenderer* gpu = nullptr;  // compoe na GPU e ja mostra o quadro; nullptr = CPU
    void (*gpu_lost)(void*) = nullptr;  // volta a mostrar o buffer da CPU (recebe flush_ctx)
    UidFn uid_fn = nullptr;                              // so para testes; nullptr = SO_PEERCRED
    void* uid_ctx = nullptr;
    ClockFn clock = nullptr;                             // so para testes; nullptr = monotonic_ns
    int log_fd = 2;
    bool boot_anim = false;  // tela de boot ate o launcher (o daemon liga; testes, nao)
    uint32_t nav_h = 0;  // barra de navegacao (o daemon usa nav_height_for; testes, 0)
};

class Ddsd : public InputHandler {
public:
    explicit Ddsd(const DdsConfig& cfg);
    ~Ddsd();
    Ddsd(const Ddsd&) = delete;
    Ddsd& operator=(const Ddsd&) = delete;

    // Aloca o back buffer, escuta nos sockets e marca a tela inteira para o primeiro quadro.
    // false (com uma linha no log) se algum passo falhar.
    bool start();
    // Um turno, esperando no maximo max_wait_ms (-1 = o que o compositor pedir). Devolve quantos
    // eventos de socket tratou.
    int step(int max_wait_ms);
    void shutdown() { server_.shutdown(); }

    Server& server() { return server_; }
    Core& core() { return core_; }
    uint64_t frames() const { return comp_.frames(); }
    InputRouter& router() { return router_; }

    // InputHandler: o que o inputd manda vai para o roteador.
    void on_input(const Msg& m) override;
    void on_input_closed() override { router_.on_closed(); }

private:
    void log(const char* msg);
    bool app_shown() const;  // algum app (o launcher) ja mostrou um quadro
    void watch_windows();  // uma linha de log por fato: janela criada, estado, quadro mostrado, fechada
    const char* since_touch(char* out, size_t cap);  // ", N ms apos o toque", ou vazio se nao ha toque recente

    struct Seen {
        uint32_t id;
        int state;
        bool shown;
    };
    static constexpr uint32_t kSeen = 32;
    Seen seen_[kSeen];
    uint32_t nseen_;

    DdsConfig cfg_;
    ClockFn clock_;
    MmapAllocator mem_;
    Core core_;
    Scene scene_;
    Compositor comp_;
    Server server_;
    InputRouter router_;
    BootAnim boot_;
    uint64_t touch_up_ns_;  // quando o ultimo dedo levantou (0 = nunca), para medir o atraso (R-009)
    bool flush_failed_ = false;  // para registrar a falha do flush uma vez so
    uint8_t* back_;
    uint32_t back_stride_;
};

// dds <fb> <socket> <ctl_socket> [<input_socket> [<arquivo_de_uids>]]. false se faltar argumento ou
// vier vazio. Sem <input_socket> nao ha entrada (input_path = nullptr). fb_path e o arquivo de uids
// (padrao /etc/uids) ficam apontando para o argv.
bool dds_parse_args(int argc, char** argv, const char** fb_path, DdsConfig* cfg, const char** uids_path);
// Uid do appsd na tabela (nome "appsd"). false se o arquivo nao abre, tem erro ou nao tem a linha.
bool dds_resolve_appsd_uid(const char* uids_path, uint32_t* uid);
// Uid de um servico pelo nome na tabela (ex.: "inputd"). false se o arquivo nao abre, tem erro ou nao tem a linha.
bool dds_resolve_uid(const char* uids_path, const char* name, uint32_t* uid);

// fb_path aceita uma lista separada por virgula, em ordem de preferencia (ex.: /dev/dri/card0,/dev/fb0):
// o que estiver em /dev/dri/ usa o DRM, o resto o fbdev. Abre a tela, sobe e atende ate *stop ficar diferente de zero. 0 = parada normal; 1 = nao subiu.
int dds_run(const char* fb_path, const DdsConfig& cfg, const char* uids_path, const volatile sig_atomic_t* stop);
