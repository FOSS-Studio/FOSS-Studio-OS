// A janela de um app, em C (Window.hpp). Uso:
//
//     uint64_t w = window_create();
//     if (!window_connect(w, NULL)) return 1;   // NULL: o socket do sistema
//     window_add_view(w, botao);
//     while (window_step(w, 100)) {}
//     window_destroy(w);

#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*WindowBackCallback)(void* context);

uint64_t window_create(void);
void window_destroy(uint64_t handle);

// 1: conectado, janela do tamanho da tela criada. Carrega a fonte do sistema.
int32_t window_connect(uint64_t handle, const char* socketPath);
void window_add_view(uint64_t handle, uint64_t viewHandle);
void window_set_background(uint64_t handle, uint32_t rgb);
// O que o botao Voltar faz; sem isto, fecha a janela.
void window_set_on_back(uint64_t handle, WindowBackCallback callback, void* context);
// Peca depois de mudar uma View fora de um clique.
void window_invalidate(uint64_t handle);
// Uma volta do app (desenha, espera ate timeoutMs, trata a entrada). 0: a janela fechou.
int32_t window_step(uint64_t handle, int32_t timeoutMs);
void window_close(uint64_t handle);
int32_t window_width(uint64_t handle);
int32_t window_height(uint64_t handle);

// Pixels por ponto (largura da tela / 390); vale depois de window_connect.
float window_scale(uint64_t handle);

// Troca a fonte de todos os textos. 1: carregada.
int32_t components_load_font(const char* path);

#ifdef __cplusplus
}
#endif
