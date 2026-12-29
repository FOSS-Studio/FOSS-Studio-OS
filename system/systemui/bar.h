// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// A barra de navegacao (ADR-0004, docs/systemui.md): Voltar na metade esquerda, Inicio na direita.
#pragma once
#include "../launcher/surface.h"
#include "../launcher/text.h"

#include <stdint.h>

enum class NavButton : uint8_t { None, Back, Home };

class Bar {
public:
    void resize(uint32_t w, uint32_t h);
    // Toque em pixels da janela. O botao vale ao soltar sobre o mesmo botao em que o dedo desceu.
    NavButton touch(uint32_t finger, uint32_t phase, int32_t x, int32_t y, bool* redraw);
    void draw(const Surface& s, Font& font) const;

private:
    NavButton at(int32_t x, int32_t y) const;
    static constexpr uint32_t kFingers = 10;
    uint32_t w_ = 0, h_ = 0;
    NavButton down_[kFingers] = {};
};
