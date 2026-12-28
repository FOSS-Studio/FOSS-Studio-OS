// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// O compositor do DDS: liga o nucleo (Core) a cena (Scene). Entra no Server como ActionSink e ve
// toda acao do nucleo: cria e destroi camadas, repassa MOVE, SET_OPACITY e ANIMATE, copia o
// snapshot de uma janela que vai para o fundo e mostra esse snapshot ate o primeiro quadro novo.
// O que o app desenhou so aparece em frame(), no ritmo da tela: COMMIT so marca a janela, e
// frame() chama Core::on_present (o pendente vira o exibido) e compoe de uma vez so tudo o que
// chegou, o que da a atomicidade dos grupos de TXN_BEGIN/TXN_END. Nada aqui bloqueia nem dorme.
//
// Troca de app sem tela preta: a janela que vai para o fundo continua desenhada (sem receber toque nem
// tecla) ate outra mostrar um quadro, ou por kLingerNs, so se nao houver outra por baixo. Janela segura (kLayerSecure) some na hora.
// Ordem de uso no laco do DDS: server.poll(); se due(agora): frame(...); copy_rects(...);
// server.run_actions(). O nucleo gera acoes novas dentro de frame() (BUFFER_RELEASED); o
// run_actions as entrega.
#pragma once
#include "core.h"
#include "mapped_alloc.h"
#include "scene.h"
#include "server.h"

class Compositor : public ActionSink {
public:
    static constexpr uint64_t kLingerNs = 5000000000ull;  // [P] um app que nao desenha nao prende a tela anterior
    Compositor(Core& core, MappedAllocator& mem, Scene& scene, ClockFn clock);

    void on_action(const Action& a) override;

    // Ha o que fazer: commit esperando, animacao andando ou area suja.
    bool pending() const { return ncommits_ > 0 || scene_.animating() || scene_.has_damage() || (linger_ && clock_() >= linger_until_); }
    // Em quantos ms chamar frame() (0 = ja, -1 = nada a fazer, pode dormir). O quadro minimo
    // e o periodo da tela (refresh do Core).
    int wait_ms(uint64_t now_ns) const;
    bool due(uint64_t now_ns) const { return pending() && wait_ms(now_ns) == 0; }
    // Apresenta os commits, anda as animacoes e compoe em back (stride em bytes). Devolve quantos
    // retangulos mudaram (em out) para o chamador copiar ao fb.
    uint32_t frame(uint64_t now_ns, uint8_t* back, uint32_t stride, Rect out[kDamageMax]);

    uint64_t frames() const { return frames_; }
    void set_renderer(SceneRenderer* r) { gpu_ = r; }  // nullptr = CPU
    bool on_gpu() const { return gpu_ != nullptr; }

private:
    struct Info {
        bool used;
        uint32_t id;
        bool commit;     // ha COMMIT esperando o quadro
        bool full_next;  // o layer mostra o snapshot: o proximo quadro troca tudo
        bool lingered;   // ja ficou na tela depois de ir para o fundo (nao recomeca ate voltar)
        uint64_t cur;    // handle do buffer que a camada mostra (0 = nenhum)
        Rect dmg;        // uniao das areas sujas dos commits esperando
    };
    Info* info(uint32_t win, bool create);
    void drop_info(uint32_t win);
    void sync(uint32_t win);
    void end_linger();
    void snapshot(const Action& a);

    Core& core_;
    MappedAllocator& mem_;
    Scene& scene_;
    ClockFn clock_;
    Info infos_[kMaxWindows];
    SceneRenderer* gpu_ = nullptr;
    uint32_t linger_ = 0;  // janela no fundo ainda desenhada (0 = nenhuma)
    uint64_t linger_until_ = 0;
    uint32_t ncommits_;
    uint64_t last_frame_ns_, frames_;
    bool ever_;
};
