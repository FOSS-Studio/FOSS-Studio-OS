// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Desenha a imagem de abertura no framebuffer. So a conta: quem abre o /dev/fb0 e faz o
// mmap e o boot (boot.cpp); aqui entra um ponteiro e o tamanho do que pode ser escrito,
// para testar com uma memoria comum.
#pragma once
#include <stddef.h>
#include <stdint.h>

struct SplashImage {
    const uint8_t* rgb;  // w*h pixels, 3 bytes cada, linha por linha
    int w, h;
};
struct FbGeometry {
    int w, h;          // pixels visiveis
    int stride;        // bytes por linha
    int bytes_pp;      // bytes por pixel; 3 ou 4
};

// Centraliza a imagem (corta o que passar da tela) e copia os 3 bytes de cada pixel para
// os 3 primeiros bytes do pixel da tela; o quarto byte, se houver, nao e tocado. Nunca
// escreve fora de [fb, fb+fb_size). false (sem desenhar nada) se a geometria nao serve.
bool splash_blit(uint8_t* fb, size_t fb_size, const FbGeometry& g, const SplashImage& img);
