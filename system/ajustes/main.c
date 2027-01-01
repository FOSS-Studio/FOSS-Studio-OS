// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Ajustes: primeiro app feito so com a interface publica da libcomponents.
// So mostra o que o sistema tem de verdade; a tela de chaves e de teste e diz isso.
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include <sys/statfs.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>

#include "ButtonCAPI.hpp"
#include "CardViewCAPI.hpp"
#include "ListViewCAPI.hpp"
#include "ProgressBarCAPI.hpp"
#include "SearchViewCAPI.hpp"
#include "SwitchCAPI.hpp"
#include "TextViewCAPI.hpp"
#include "ToolbarCAPI.hpp"
#include "ViewCAPI.hpp"
#include "WindowCAPI.hpp"

enum { MAIN, ABOUT, STORAGE, MEMORY, KEYS, SCREENS };
static const char* const kTitles[SCREENS] = {"Ajustes", "Sobre o aparelho", "Memória interna", "Memória", "Teste de chaves"};
enum { SECTIONS = 2, SLIDE_MS = 260 };
struct entry { int screen, section; const char* glyph; uint32_t color; };
static const struct entry kEntries[] = {
    {ABOUT, 0, "i", 0x8E8E93}, {STORAGE, 0, "\xE2\x96\xA4", 0x007AFF},
    {MEMORY, 0, "\xE2\x96\xA6", 0x34C759}, {KEYS, 1, "\xE2\x97\x89", 0xFF9500},
};
enum { ENTRIES = sizeof kEntries / sizeof kEntries[0] };

struct meter { uint64_t bar, percent, used, free; };

static uint64_t window, search, menu[SECTIONS], about, screen[SCREENS];
static struct meter storage, memory;
static int current, shown[SECTIONS][ENTRIES];
static int sliding, slide_from, slide_to;  // transicao entre telas
static long long slide_start;
static float scale;

static int P(float points) { return (int)(points * scale + 0.5f); }

static long long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void place(uint64_t parent, uint64_t v, int x, int y, int w, int h) {
    view_set_position(v, x, y);
    view_set_size(v, w, h);
    view_add_child(parent, v);
}

static void row(const char* name, const char* value) { listview_add_item_value(about, name, value); }

// A memoria interna e o /data (disco separado, quando ha). Disco com erro vira tmpfs: nao ha o que mostrar.
static int internal_memory(struct statvfs* d) {
    struct statfs f;
    if (statfs("/data", &f) != 0 || f.f_type == 0x01021994 /* TMPFS_MAGIC */) return 0;
    return statvfs("/data", d) == 0;
}

// Lido ao entrar na tela, para memoria e tempo ligado nao ficarem velhos.
static void fill_about(void) {
    char t[64];
    struct utsname u;
    struct sysinfo s;
    struct statvfs d;
    const int has_u = uname(&u) == 0, has_s = sysinfo(&s) == 0;
    listview_clear_items(about);
    row("Modelo", "FOSS-Studio Prototype");
    row("Sistema", "FOSS-Studio OS");
    row("Kernel", has_u ? u.release : "indisponível");
    row("Arquitetura", has_u ? u.machine : "indisponível");
    snprintf(t, sizeof t, "%ld", sysconf(_SC_NPROCESSORS_ONLN));
    row("Núcleos", t);
    if (has_s) {
        const unsigned long long unit = s.mem_unit;
        snprintf(t, sizeof t, "%llu MB", s.totalram * unit >> 20);
        row("Memória RAM", t);
        snprintf(t, sizeof t, "%llu MB", s.freeram * unit >> 20);
        row("RAM livre", t);
        snprintf(t, sizeof t, "%ld h %ld min", s.uptime / 3600, s.uptime / 60 % 60);
        row("Ligado há", t);
    }
    if (internal_memory(&d)) {
        snprintf(t, sizeof t, "%llu MB", (unsigned long long)d.f_blocks * d.f_frsize >> 20);
        row("Memória interna", t);
        snprintf(t, sizeof t, "%llu MB", (unsigned long long)d.f_bavail * d.f_frsize >> 20);
        row("Interna livre", t);
    } else {
        row("Memória interna", "indisponível");
    }
    snprintf(t, sizeof t, "%d x %d", window_width(window), window_height(window));
    row("Tela", t);
}

static void set_meter(const struct meter* m, unsigned long long total, unsigned long long avail) {
    char t[64];
    const int pct = total ? (int)((total - avail) * 100 / total) : 0;
    progressbar_set_progress(m->bar, pct);
    snprintf(t, sizeof t, "%d%% em uso", pct);
    textview_set_text(m->percent, t);
    snprintf(t, sizeof t, "Usado: %llu MB de %llu MB", (total - avail) >> 20, total >> 20);
    textview_set_text(m->used, t);
    snprintf(t, sizeof t, "Livre: %llu MB", avail >> 20);
    textview_set_text(m->free, t);
}

static void fill_storage(void) {
    struct statvfs d;
    if (internal_memory(&d))
        set_meter(&storage, (unsigned long long)d.f_blocks * d.f_frsize, (unsigned long long)d.f_bavail * d.f_frsize);
    else
        textview_set_text(storage.percent, "indisponível");
}

// MemAvailable conta o cache que o kernel devolve; sem /proc, sobra a memoria totalmente livre.
static void fill_memory(void) {
    struct sysinfo s;
    if (sysinfo(&s) != 0) {
        textview_set_text(memory.percent, "indisponível");
        return;
    }
    unsigned long long avail = (unsigned long long)s.freeram * s.mem_unit, kb;
    FILE* f = fopen("/proc/meminfo", "r");
    if (f) {
        char line[128];
        while (fgets(line, sizeof line, f))
            if (sscanf(line, "MemAvailable: %llu", &kb) == 1) avail = kb * 1024;
        fclose(f);
    }
    set_meter(&memory, (unsigned long long)s.totalram * s.mem_unit, avail);
}

// Menu em secoes, filtrado pela busca; secao vazia some e a de baixo sobe.
static void fill_menu(void) {
    const char* q = searchview_get_query(search);
    int y = P(112);
    for (int s = 0; s < SECTIONS; s++) {
        int n = 0;
        listview_clear_items(menu[s]);
        for (int i = 0; i < ENTRIES; i++)
            if (kEntries[i].section == s && (!*q || strcasestr(kTitles[kEntries[i].screen], q))) {
                listview_add_item_icon(menu[s], kTitles[kEntries[i].screen], kEntries[i].glyph, kEntries[i].color);
                shown[s][n++] = kEntries[i].screen;
            }
        view_set_visible(menu[s], n > 0);
        view_set_position(menu[s], P(16), y);
        view_set_size(menu[s], window_width(window) - P(32), P(32) + n * P(44));
        if (n) y += P(32) + n * P(44) + P(12);
    }
    window_invalidate(window);
}

// Um passo da transicao: a tela de cima anda a largura toda; a de baixo, um terco dela.
static void slide(void) {
    const int w = window_width(window), forward = slide_to != MAIN;
    float t = (float)(now_ms() - slide_start) / SLIDE_MS;
    if (t > 1) t = 1;
    const float e = 1 - (1 - t) * (1 - t) * (1 - t);
    view_set_position(screen[slide_to], (int)(forward ? w * (1 - e) : -w * 0.3f * (1 - e)), P(32));
    view_set_position(screen[slide_from], (int)(forward ? -w * 0.3f * e : w * e), P(32));
    if (t >= 1) {
        view_set_visible(screen[slide_from], 0);
        sliding = 0;
    }
    window_invalidate(window);
}

static void go(int s) {
    if (s == current || sliding) return;
    if (s == ABOUT) fill_about();
    if (s == STORAGE) fill_storage();
    if (s == MEMORY) fill_memory();
    slide_from = current;
    slide_to = current = s;
    sliding = 1;
    slide_start = now_ms();
    view_set_visible(screen[s], 1);
    slide();
}

static void on_search(void* c) { (void)c; fill_menu(); }
static void on_menu(void* c) {
    const int s = (int)(size_t)c, i = listview_get_selected(menu[s]);
    if (current == MAIN && i >= 0 && i < ENTRIES) go(shown[s][i]);
}
static void on_back(void* c) {
    (void)c;
    if (current != MAIN) go(MAIN);
    else window_close(window);
}
static void on_toolbar_back(void* c) { (void)c; if (current != MAIN) go(MAIN); }

static uint64_t text(uint64_t parent, const char* value, int x, int y, int w, int h, int size, int gray) {
    const uint64_t v = textview_create();
    textview_set_text(v, value);
    textview_set_text_size(v, (float)P(size));
    if (gray) textview_set_text_color(v, 110, 110, 115);
    place(parent, v, x, y, w, h);
    return v;
}

static struct meter make_meter(uint64_t parent) {
    const int w = window_width(window), m = P(16), inner = w - 4 * m;
    const uint64_t card = cardview_create();
    place(parent, card, m, P(60), w - 2 * m, P(150));
    struct meter r;
    r.percent = text(card, "", m, P(14), inner, P(36), 28, 0);
    textview_set_bold(r.percent, 1);
    r.bar = progressbar_create();
    progressbar_set_show_percent(r.bar, 0);
    place(card, r.bar, m, P(62), inner, P(10));
    r.used = text(card, "", m, P(86), inner, P(22), 15, 1);
    r.free = text(card, "", m, P(112), inner, P(22), 15, 1);
    return r;
}

int main(int argc, char** argv) {
    window = window_create();
    if (!window || !window_connect(window, argc > 1 ? argv[1] : "/dev/socket/dds")) return 1;
    scale = window_scale(window);
    const int w = window_width(window), h = window_height(window), m = P(16), top = P(32) + P(44);
    window_set_background(window, 0xF2F2F7);
    window_set_on_back(window, on_back, NULL);

    for (int i = 0; i < SCREENS; i++) {
        screen[i] = view_create();
        view_set_background_color(screen[i], 0xFFF2F2F7u);
        view_set_position(screen[i], 0, P(32));
        view_set_size(screen[i], w, h - P(32));
        view_set_visible(screen[i], i == MAIN);
        window_add_view(window, screen[i]);
        if (i == MAIN) continue;
        const uint64_t bar = toolbar_create();
        toolbar_set_title(bar, kTitles[i]);
        toolbar_set_show_back(bar, 1);
        toolbar_set_on_back_click_callback(bar, on_toolbar_back, NULL);
        place(screen[i], bar, 0, 0, w, P(44));
    }

    const uint64_t title = text(screen[MAIN], kTitles[MAIN], m, P(8), w - 2 * m, P(44), 34, 0);
    textview_set_bold(title, 1);
    search = searchview_create();
    searchview_set_hint(search, "Buscar");
    searchview_set_on_change_callback(search, on_search, NULL);
    place(screen[MAIN], search, m, P(60), w - 2 * m, P(40));
    for (int i = 0; i < SECTIONS; i++) {
        menu[i] = listview_create();
        listview_set_header(menu[i], i ? "TESTE" : "GERAL");
        listview_set_show_chevron(menu[i], 1);
        listview_set_on_item_click_callback(menu[i], on_menu, (void*)(size_t)i);
        view_add_child(screen[MAIN], menu[i]);
    }
    fill_menu();
    storage = make_meter(screen[STORAGE]);
    text(screen[STORAGE], "Disco do sistema (/) deste aparelho virtual.", m, P(218), w - 2 * m, P(24), 13, 1);
    memory = make_meter(screen[MEMORY]);

    about = listview_create();
    listview_set_header(about, "ESTE APARELHO");
    place(screen[ABOUT], about, m, P(52), w - 2 * m, h - top - P(24));

    const uint64_t card = cardview_create();
    place(screen[KEYS], card, m, P(60), w - 2 * m, 3 * P(44));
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
    place(screen[KEYS], note, m, P(60) + 3 * P(44) + P(8), w - 2 * m, P(24));

    while (window_step(window, sliding ? 16 : 100))
        if (sliding) slide();
    window_destroy(window);
    return 0;
}
