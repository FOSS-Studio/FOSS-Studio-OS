// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// App de prova da libcomponents: escrito em C, so com a interface publica. Um botao troca a cor do
// fundo; Voltar fecha.
#include "components.h"

#include <stddef.h>
#include <unistd.h>

static uint64_t window;
static int green;

static void on_click(void* context) {
    (void)context;
    green = !green;
    window_set_background(window, green ? 0x2E7D32 : 0x2557D6);
}

int main(int argc, char** argv) {
    window = window_create();
    int connected = 0;
    for (int i = 0; i < 50 && !connected; i++) {
        connected = window_connect(window, argc > 1 ? argv[1] : NULL);
        if (!connected) usleep(100000);
    }
    if (!connected) return 1;
    const int32_t w = window_width(window), h = window_height(window);
    window_set_background(window, 0x2557D6);
    const uint64_t button = button_create();
    view_set_position(button, w / 8, h / 2 - h / 20);
    view_set_size(button, w * 3 / 4, h / 10);
    view_set_background_color(button, 0xFFFFFFFFu);
    button_set_text(button, "Tocar");
    button_set_text_color(button, 20, 22, 26);
    view_set_on_click_callback(button, on_click, NULL);
    window_add_view(window, button);
    while (window_step(window, 100)) {}
    window_destroy(window);
    view_release(button);
    return 0;
}
