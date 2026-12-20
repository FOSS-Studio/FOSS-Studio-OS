// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// App de demonstracao: tela cheia numa cor que depende do uid, com o uid em digitos grandes (sete segmentos),
// e sai ao toque. Serve para provar o ciclo grade -> app na frente -> volta ao launcher. Nao e um app de
// verdade: nao tem permissao nenhuma e nao precisa de fonte.
#pragma once
#include <stdint.h>

// Cor de fundo (0xAARRGGBB, opaca) para o uid. Sempre escura o bastante para o branco dos digitos aparecer.
uint32_t demo_bg(uint32_t uid);
// Desenha o quadro inteiro em px (BGRA de 32 bits, stride em bytes).
void demo_draw(uint8_t* px, uint32_t stride, uint32_t w, uint32_t h, uint32_t uid);
