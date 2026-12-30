// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ajustes: primeiro app feito so com a interface publica da libcomponents.
// So mostra o que o sistema tem de verdade; a tela de chaves e de teste e diz isso.
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "ButtonCAPI.hpp"
#include "CardViewCAPI.hpp"
#include "ListViewCAPI.hpp"
#include "SearchViewCAPI.hpp"
#include "SwitchCAPI.hpp"
#include "TextViewCAPI.hpp"
#include "ToolbarCAPI.hpp"
#include "ViewCAPI.hpp"
#include "WindowCAPI.hpp"

enum { MAIN, ABOUT, KEYS, SCREENS };
static const char* const kTitles[SCREENS] = {"Ajustes", "Sobre o aparelho", "Teste de chaves"};
static const char* const kEntries[] = {"Sobre o aparelho", "Teste de chaves"};

static uint64_t window, bar, search, menu, about, screen[SCREENS];
static int current, shown[2];
static float scale;

static int P(float points) { return (int)(points * scale + 0.5f); }

static void place(uint64_t parent, uint64_t v, int x, int y, int w, int h) {
    view_set_position(v, x, y);
    view_set_size(v, w, h);
    view_add_child(parent, v);
}

static void row(const char* name, const char* value) { listview_add_item_value(about, name, value); }

// Lido ao entrar na tela, para memoria e tempo ligado nao ficarem velhos.
static void fill_about(void) {
    char t[64];
    struct utsname u;
    struct sysinfo s;
    struct statvfs d;
    const int has_u = uname(&u) == 0, has_s = sysinfo(&s) == 0;
    listview_clear_items(about);
    row("Sistema", "FOSS-Studio OS");
    row("Kernel", has_u ? u.release : "indisponível");
    row("Arquitetura", has_u ? u.machine : "indisponível");
    snprintf(t, sizeof t, "%ld", sysconf(_SC_NPROCESSORS_ONLN));
    row("Núcleos", t);
    if (has_s) {
        const unsigned long long unit = s.mem_unit;
        snprintf(t, sizeof t, "%llu MB", s.totalram * unit >> 20);
        row("Memória", t);
        snprintf(t, sizeof t, "%llu MB", s.freeram * unit >> 20);
        row("Memória livre", t);
        snprintf(t, sizeof t, "%ld h %ld min", s.uptime / 3600, s.uptime / 60 % 60);
        row("Ligado há", t);
    }
    if (statvfs("/", &d) == 0) {
        snprintf(t, sizeof t, "%llu MB", (unsigned long long)d.f_bavail * d.f_frsize >> 20);
        row("Espaço livre", t);
    }
    snprintf(t, sizeof t, "%d x %d", window_width(window), window_height(window));
    row("Tela", t);
}

static void fill_menu(void) {
    const char* q = searchview_get_query(search);
    int n = 0;
    listview_clear_items(menu);
    for (int i = 0; i < 2; i++)
        if (!*q || strcasestr(kEntries[i], q)) {
            listview_add_item(menu, kEntries[i]);
            shown[n++] = i;
        }
    view_set_size(menu, window_width(window) - P(32), P(32) + n * P(44));
    window_invalidate(window);
}

static void go(int s) {
    if (s == ABOUT) fill_about();
    current = s;
    for (int i = 0; i < SCREENS; i++) view_set_visible(screen[i], i == s);
    toolbar_set_title(bar, kTitles[s]);
    toolbar_set_show_back(bar, s != MAIN);
    window_invalidate(window);
}

static void on_search(void* c) { (void)c; fill_menu(); }
static void on_menu(void* c) {
    (void)c;
    const int i = listview_get_selected(menu);
    if (i >= 0 && i < 2) go(shown[i] == 0 ? ABOUT : KEYS);
}
static void on_toolbar_back(void* c) { (void)c; if (current != MAIN) go(MAIN); }
static void on_back(void* c) {
    (void)c;
    if (current != MAIN) go(MAIN);
    else window_close(window);
}

int main(int argc, char** argv) {
    window = window_create();
    if (!window || !window_connect(window, argc > 1 ? argv[1] : "/dev/socket/dds")) return 1;
    scale = window_scale(window);
    const int w = window_width(window), h = window_height(window), m = P(16), top = P(32) + P(44);
    window_set_background(window, 0xF2F2F7);
    window_set_on_back(window, on_back, NULL);

    bar = toolbar_create();
    view_set_position(bar, 0, P(32));
    view_set_size(bar, w, P(44));
    toolbar_set_on_back_click_callback(bar, on_toolbar_back, NULL);
    window_add_view(window, bar);
    for (int i = 0; i < SCREENS; i++) {
        screen[i] = view_create();
        view_set_position(screen[i], 0, top);
        view_set_size(screen[i], w, h - top);
        window_add_view(window, screen[i]);
    }

    search = searchview_create();
    searchview_set_hint(search, "Buscar");
    searchview_set_on_change_callback(search, on_search, NULL);
    place(screen[MAIN], search, m, P(12), w - 2 * m, P(40));
    menu = listview_create();
    listview_set_header(menu, "SISTEMA");
    listview_set_show_chevron(menu, 1);
    listview_set_on_item_click_callback(menu, on_menu, NULL);
    place(screen[MAIN], menu, m, P(64), w - 2 * m, P(120));
    fill_menu();

    about = listview_create();
    listview_set_header(about, "ESTE APARELHO");
    place(screen[ABOUT], about, m, P(8), w - 2 * m, h - top - P(24));

    const uint64_t card = cardview_create();
    place(screen[KEYS], card, m, P(16), w - 2 * m, 3 * P(44));
    for (int i = 0; i < 3; i++) {
        char name[16];
        snprintf(name, sizeof name, "Chave %d", i + 1);
        const uint64_t sw = switch_create();
        switch_set_text(sw, name);
        place(card, sw, m, i * P(44), w - 4 * m, P(44));
    }
    const uint64_t note = textview_create();
    textview_set_text(note, "Só para testar: não muda nada no sistema.");
    textview_set_text_color(note, 110, 110, 115);
    textview_set_text_size(note, (float)P(14));
    place(screen[KEYS], note, m, P(16) + 3 * P(44) + P(8), w - 2 * m, P(24));

    go(MAIN);
    while (window_step(window, 100)) {
    }
    window_destroy(window);
    return 0;
}
