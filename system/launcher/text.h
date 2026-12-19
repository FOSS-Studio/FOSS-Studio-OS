// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Texto com stb_truetype (system/render/stb_truetype.h, o mesmo do render.c). A fonte vem de um
// arquivo da pasta do proprio app (o Landlock deixa ler); texto invalido (UTF-8 torto, controle) nunca
// derruba: byte ruim vira '?', controle e pulado.
#pragma once
#include "surface.h"

#include <stddef.h>

class Font {
public:
    Font();
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    bool load(const char* path);                    // ate 4 MiB; false = nao carregou (nada muda)
    bool load_mem(const uint8_t* data, size_t n);   // copia os bytes
    bool loaded() const { return loaded_; }

    // Largura em pixels do texto inteiro, na altura `px` (4 a 200).
    int measure(const char* utf8, int px);
    // Desenha numa linha so; (x, y) e o canto de cima a esquerda. Se passar de max_w, corta e poe "...".
    // rgb = 0xRRGGBB, alpha 0..255. Devolve a largura desenhada. Fora da superficie e cortado.
    int draw(const Surface& s, int x, int y, int px, uint32_t rgb, uint32_t alpha, const char* utf8, int max_w);
    // Altura de uma linha na altura `px`.
    int line_height(int px);

private:
    struct Glyph {
        int cp, px, w, h, xoff, yoff, adv;
        uint8_t* bmp;
        bool used;
    };
    struct Impl;
    const Glyph* glyph(int cp, int px);
    int fit(const char* utf8, int px, int max_w, size_t* cut_bytes, bool* cut);
    Impl* impl_;
    bool loaded_;
    static constexpr int kCache = 512;
    Glyph cache_[kCache];
    void clear_cache();
};

// Um codepoint de UTF-8 em *i (avanca). Sequencia torta, superlonga, sobreposta, substituto ou
// acima de U+10FFFF: devolve '?' e avanca um byte. Devolve 0 no fim.
int utf8_next(const char* s, size_t* i);
