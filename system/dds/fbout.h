// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Saida para o framebuffer (fbdev): le o formato da tela, mapeia a memoria e converte o back buffer
// do compositor (BGRA pre-multiplicado de 32 bits) para o formato real, so nas areas sujas.
// Como as camadas ja estao pre-multiplicadas e o fundo e preto, descartar o alfa da o resultado certo.
// Supoe fb em little-endian (aarch64 e x86); em outro byte order a conversao nao vale.
#pragma once
#include "scene.h"

#include <linux/fb.h>
#include <stddef.h>
#include <stdint.h>

// Onde ficam os canais na palavra de bpp bits (offset = bit menos significativo, len = bits).
struct FbFormat {
    uint32_t bpp;  // 16, 24 ou 32
    uint8_t ro, rl, go, gl, bo, bl;
};

struct FbInfo {
    uint32_t w, h, stride;  // stride em bytes
    FbFormat fmt;
    uint32_t refresh_mhz;
    uint8_t* mem;  // mapeado (ou, nos testes, memoria comum); nullptr ate abrir
    size_t size;
};

// Confere se a tela serve (truecolor, 16/24/32 bpp, canais de 1 a 8 bits que cabem e nao se
// sobrepoem, sem pan e sem formato "nonstd") e preenche w, h, stride, fmt e refresh (mem fica nula).
bool fb_format_from(const fb_var_screeninfo& v, const fb_fix_screeninfo& f, FbInfo* out);
// Taxa de atualizacao em mHz pelo clock de pixel e pelas margens; 60000 se o driver nao diz
// ou se der fora de 20 a 240 Hz.
uint32_t fb_refresh_mhz(const fb_var_screeninfo& v);

// Copia as areas r[0..n) do back (BGRA, 4 bytes/pixel) para o fb convertendo. Os retangulos tem de
// estar dentro da tela. 32 bpp em BGRA e em RGBA tem caminho rapido; o resto usa o generico.
// Bits sem canal (o byte do alfa em 32 bpp) ficam indefinidos: o caminho rapido repassa o alfa do
// back buffer e o generico grava zero.
void fb_copy_rects(const uint8_t* back, uint32_t back_stride, uint8_t* fb, uint32_t fb_stride, const Rect* r, uint32_t n, const FbFormat& f);
void fb_copy_rects_generic(const uint8_t* back, uint32_t back_stride, uint8_t* fb, uint32_t fb_stride, const Rect* r, uint32_t n, const FbFormat& f);

class Fbdev {
public:
    Fbdev() : fd_(-1) { info_ = FbInfo{}; }
    ~Fbdev() { close_dev(); }
    Fbdev(const Fbdev&) = delete;
    Fbdev& operator=(const Fbdev&) = delete;
    // Abre, le o formato e mapeia. false (e nada aberto) se falhar; errno ficou do que falhou.
    bool open_dev(const char* path);
    void close_dev();
    const FbInfo& info() const { return info_; }

private:
    int fd_;
    FbInfo info_;
};
