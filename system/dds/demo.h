// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// App de prova do compositor (ddsdemo): um fundo opaco em degrade e uma caixa translucida com listras
// que andam, redesenhada a cada FRAME. O DDS anima posicao, opacidade e escala da caixa sozinho
// (ANIMATE). Serve para ver no QEMU grafico, de uma vez, camadas, mistura, oclusao, animacao,
// buffers triplos e o ritmo de FRAME. Reage a entrada: o dedo no fundo leva a caixa, um toque na
// caixa alterna a opacidade dela e ESC sai (cada toque e tecla vai para o log).
#pragma once
#include "client.h"

#include <signal.h>

// Cor do fundo (BGRA pre-multiplicado, opaco) no pixel (x, y) de uma tela w x h.
uint32_t demo_bg_px(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
// Caixa (w x h da tela): tamanho e posicao inicial.
void demo_box_geometry(uint32_t sw, uint32_t sh, uint32_t* w, uint32_t* h, int32_t* x, int32_t* y);

// Conecta, cria as duas janelas e roda ate `seconds` segundos (0 = ate *stop). Fecha tudo ao sair.
// 0 = ok, 1 = nao conectou, 2 = falhou no meio. log_fd < 0 = silencioso.
int run_demo(const char* socket_path, int seconds, const volatile sig_atomic_t* stop, int log_fd);
