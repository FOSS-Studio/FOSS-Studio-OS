// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A tela de boot: o nome do sistema surge grande e borrado, encolhe e vai ficando nitido. E uma camada
// opaca da propria cena, na frente de todas, entao serve para a CPU e para a GPU. Sai quando o primeiro
// app (o launcher) mostrar um quadro e a animacao tiver terminado, ou depois de um teto, se ele nao vier.
#pragma once
#include "scene.h"

#include <stddef.h>
#include <stdint.h>

class BootAnim {
public:
    static constexpr uint32_t kLayerId = 0xFFFFFFFFu;  // o nucleo numera as janelas a partir de 1
    static constexpr uint32_t kBand = 1000;            // acima do teclado, da barra e dos servicos
    static constexpr uint64_t kSharpenNs = 1200000000ull;  // [P] do borrao ao nitido
    static constexpr uint64_t kHoldNs = 400000000ull;      // [P] tempo minimo nitido
    static constexpr uint64_t kGiveUpNs = 30000000000ull;  // [P] sem launcher, libera a tela
    static constexpr uint32_t kZoom = 140;                 // [P] tamanho do borrao no comeco, em % do final
    static constexpr uint64_t kStepNs = 33000000ull;       // [P] um passo do borrao

    BootAnim() = default;
    ~BootAnim();
    BootAnim(const BootAnim&) = delete;
    BootAnim& operator=(const BootAnim&) = delete;

    // Cria a camada (preta) por cima da cena. false sem memoria: o boot segue sem animacao.
    bool start(Scene& scene, uint64_t now_ns);
    // Atualiza o desenho para o horario e, quando for a hora, tira a camada.
    void advance(Scene& scene, uint64_t now_ns, bool app_shown);
    bool active() const { return px_ != nullptr; }
    // Em quantos ms chamar advance() de novo (-1 = inativa).
    int wait_ms(uint64_t now_ns, bool app_shown) const;

private:
    void draw(Scene& scene, uint32_t step);
    void stop(Scene& scene);

    uint8_t* px_ = nullptr;    // tela inteira, BGRA
    uint8_t* mask_ = nullptr;  // duas areas de cw_ x ch_: o desenho e o rascunho do borrao
    uint32_t w_ = 0, h_ = 0;
    uint32_t tw_ = 0, th_ = 0;  // tamanho final do texto
    uint32_t cw_ = 0, ch_ = 0, radius_ = 0, step_ = 0;
    int32_t cx_ = 0, cy_ = 0;  // canto da area do texto na tela (pode ser negativo)
    uint64_t t0_ = 0;
};
