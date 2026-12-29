// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Teclado na tela (ADR-0003, docs/teclado.md): disposicao das teclas, toque e desenho. Sem DDS.
#pragma once
#include "../launcher/surface.h"
#include "../launcher/text.h"

#include <stdint.h>

enum class KeyKind : uint8_t { Char, Shift, Backspace, Page, Space, Enter };

struct Key {
    KeyKind kind;
    uint32_t cp;  // so para Char
    int32_t x, y, w, h;
};

constexpr uint32_t kMaxKeys = 48, kFingers = 10;

// Altura do teclado para uma tela w x h: 4 linhas, no maximo 40% da altura.
uint32_t keyboard_height_for(uint32_t screen_w, uint32_t screen_h);

class Keyboard {
public:
    Keyboard();
    void resize(uint32_t w, uint32_t h);
    void reset();  // letras, sem shift, nenhum dedo

    // Toque em pixels da janela, com a fase do DDS. Devolve o codepoint a digitar (0 = nenhum): a tecla
    // vale ao soltar, sobre a mesma tecla em que o dedo desceu. *redraw = o desenho mudou.
    uint32_t touch(uint32_t finger, uint32_t phase, int32_t x, int32_t y, bool* redraw);
    void draw(const Surface& s, Font& font) const;

    uint32_t count() const { return n_; }
    const Key& key(uint32_t i) const { return keys_[i]; }
    bool shift() const { return shift_; }
    bool symbols() const { return symbols_; }

private:
    void layout();
    void row(const char* chars, int r, int32_t left, int32_t cell);
    void add(KeyKind k, uint32_t cp, int32_t x, int32_t y, int32_t w);
    int at(int32_t x, int32_t y) const;

    uint32_t w_, h_, n_;
    bool shift_, symbols_;
    Key keys_[kMaxKeys];
    int down_[kFingers];  // tecla sob cada dedo (-1 = nenhuma)
};
