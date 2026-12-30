// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Vitrine da libcomponents: os 45 componentes em paginas, em C e so com a interface publica.
// "<" e ">" no topo trocam de pagina; Voltar fecha. Serve para ver o que ja funciona e o que falta.
#include "components.h"

#include <stddef.h>
#include <stdio.h>
#include <unistd.h>

#define MAX_PAGES 12

static uint64_t window, title, pages[MAX_PAGES];
static const char* names[MAX_PAGES];
static int count, current;
static int32_t W, H, U;  // tela e unidade: 1/360 da largura

static void show_page(int i) {
    current = (i + count) % count;
    for (int k = 0; k < count; k++) view_set_visible(pages[k], k == current);
    toolbar_set_title(title, names[current]);
    window_invalidate(window);
}
static void on_prev(void* c) { (void)c; show_page(current - 1); }
static void on_next(void* c) { (void)c; show_page(current + 1); }

// cria uma View ja com lugar e tamanho (em unidades) e a poe na pagina
static uint64_t place(uint64_t parent, uint64_t v, int x, int y, int w, int h) {
    view_set_position(v, x * U, y * U);
    view_set_size(v, w * U, h * U);
    view_add_child(parent, v);
    return v;
}

static uint64_t label(uint64_t parent, int x, int y, int w, const char* text, float size) {
    const uint64_t t = textview_create();
    textview_set_text(t, text);
    textview_set_text_color(t, 110, 110, 115);
    textview_set_text_size(t, size * (float)U);
    return place(parent, t, x, y, w, 18);
}

// nome do componente e, abaixo, o proprio componente
static uint64_t item(uint64_t page, uint64_t v, const char* name, int y, int h) {
    label(page, 16, y, 328, name, 12);
    return place(page, v, 16, y + 23, 328, h);
}

static uint64_t new_page(const char* name) {
    const uint64_t p = view_create();
    view_set_position(p, 0, 80 * U);
    view_set_size(p, W, H - 80 * U);
    names[count] = name;
    pages[count++] = p;
    window_add_view(window, p);
    return p;
}

static void page_buttons(void) {
    const uint64_t p = new_page("Botões");
    uint64_t v = button_create();
    button_set_text(v, "Button");
    item(p, v, "Button", 8, 44);
    v = togglebutton_create();
    togglebutton_set_text_on(v, "Ligado");
    togglebutton_set_text_off(v, "Desligado");
    item(p, v, "ToggleButton", 82, 44);
    v = fab_create();
    fab_set_icon(v, "+");
    view_set_background_color(v, 0xFF2557D6u);
    label(p, 16, 156, 328, "FloatingActionButton", 12);
    place(p, v, 16, 179, 56, 56);
    v = imagebutton_create();
    view_set_background_color(v, 0xFFE3E6EBu);
    label(p, 180, 156, 160, "ImageButton", 12);
    place(p, v, 180, 179, 56, 56);
    v = chip_create();
    chip_set_text(v, "Chip");
    chip_set_closeable(v, 1);
    item(p, v, "Chip", 244, 36);
}

static void page_choice(void) {
    const uint64_t p = new_page("Escolha");
    uint64_t v = checkbox_create();
    checkbox_set_text(v, "CheckBox");
    checkbox_set_text_color(v, 20, 22, 26);
    item(p, v, "CheckBox", 8, 36);
    v = radiobutton_create();
    radiobutton_set_text(v, "RadioButton");
    radiobutton_set_text_color(v, 20, 22, 26);
    item(p, v, "RadioButton", 74, 36);
    v = switch_create();
    switch_set_text(v, "Switch");
    item(p, v, "Switch", 140, 36);
    v = spinner_create();
    spinner_add_item(v, "Primeiro");
    spinner_add_item(v, "Segundo");
    item(p, v, "Spinner", 206, 40);
    v = ratingbar_create();
    ratingbar_set_rating(v, 3.0f);
    item(p, v, "RatingBar", 276, 40);
    v = seekbar_create();
    seekbar_set_value(v, 40);
    item(p, v, "SeekBar", 346, 40);
}

static void page_text(void) {
    const uint64_t p = new_page("Texto");
    uint64_t v = textview_create();
    textview_set_text(v, "Um texto de exemplo");
    textview_set_text_color(v, 20, 22, 26);
    textview_set_text_size(v, 18.0f * (float)U);
    item(p, v, "TextView", 8, 36);
    v = edittext_create();
    edittext_set_hint(v, "Digite aqui");
    item(p, v, "EditText (ainda sem teclado)", 74, 40);
    v = autocompletetextview_create();
    autocompletetextview_set_hint(v, "Comece a digitar");
    item(p, v, "AutoCompleteTextView", 144, 40);
    v = searchview_create();
    searchview_set_hint(v, "Buscar");
    item(p, v, "SearchView", 214, 40);
    v = textclock_create();
    textclock_set_text_color(v, 20, 22, 26);
    item(p, v, "TextClock", 284, 60);
}

static void page_pickers(void) {
    const uint64_t p = new_page("Seletores");
    uint64_t v = numberpicker_create();
    numberpicker_set_value(v, 5);
    item(p, v, "NumberPicker", 8, 100);
    v = datepicker_create();
    datepicker_set_day(v, 29);
    datepicker_set_month(v, 12);
    datepicker_set_year(v, 2026);
    item(p, v, "DatePicker", 140, 120);
    v = timepicker_create();
    timepicker_set_hour(v, 14);
    timepicker_set_minute(v, 30);
    item(p, v, "TimePicker", 292, 120);
}

static void page_layout(void) {
    const uint64_t p = new_page("Layout");
    uint64_t v = linearlayout_create();
    linearlayout_set_horizontal(v, 1);
    linearlayout_set_gap(v, 8 * U);
    item(p, v, "LinearLayout", 8, 40);
    for (int i = 0; i < 3; i++) {
        const uint64_t c = view_create();
        view_set_size(c, 60 * U, 40 * U);
        view_set_background_color(c, 0xFF2557D6u);
        view_add_child(v, c);
    }
    linearlayout_relayout(v);
    v = framelayout_create();
    view_set_background_color(v, 0xFFE3E6EBu);
    item(p, v, "FrameLayout", 74, 40);
    v = cardview_create();
    view_set_background_color(v, 0xFFFFFFFFu);
    cardview_set_radius(v, 12 * U);
    cardview_set_elevation(v, 4 * U);
    item(p, v, "CardView", 140, 60);
    label(p, 16, 232, 328, "Divider e Space", 12);
    place(p, divider_create(), 16, 254, 328, 2);
    place(p, space_create(), 16, 258, 328, 16);
    v = accordion_create();
    accordion_add_item(v, "Secao 1", "Conteudo da secao");
    accordion_add_item(v, "Secao 2", "Mais conteudo");
    item(p, v, "Accordion", 282, 130);
}

static void page_lists(void) {
    const uint64_t p = new_page("Listas");
    uint64_t v = listview_create();
    listview_add_item(v, "Item um");
    listview_add_item(v, "Item dois");
    listview_add_item(v, "Item tres");
    for (int i = 4; i <= 20; i++) {
        char n[16];
        snprintf(n, sizeof n, "Item %d", i);
        listview_add_item(v, n);
    }
    listview_set_header(v, "SEÇÃO");
    listview_set_show_chevron(v, 1);
    item(p, v, "ListView", 8, 150);
    v = gridview_create();
    for (int i = 0; i < 6; i++) gridview_add_item(v, "Item");
    gridview_set_columns(v, 3);
    item(p, v, "GridView", 188, 100);
    v = scrollview_create();
    view_set_background_color(v, 0xFFE3E6EBu);
    item(p, v, "ScrollView (arraste)", 316, 30);
    for (int i = 0; i < 6; i++) label(v, 8, 4 + i * 22, 300, i % 2 ? "outra linha" : "uma linha", 12);
    v = horizontalscrollview_create();
    view_set_background_color(v, 0xFFE3E6EBu);
    item(p, v, "HorizontalScrollView (arraste)", 374, 30);
    for (int i = 0; i < 12; i++) {
        const uint64_t box = view_create();
        view_set_background_color(box, i % 2 ? 0xFF007AFFu : 0xFF34C759u);
        place(v, box, 4 + i * 48, 4, 40, 22);
    }
    v = viewpager_create();
    viewpager_add_page(v, "Pagina A");
    viewpager_add_page(v, "Pagina B");
    item(p, v, "ViewPager", 432, 60);
}

static void page_navigation(void) {
    const uint64_t p = new_page("Navegação");
    uint64_t v = statusbar_create();
    statusbar_set_time(v, "14:30");
    statusbar_set_battery(v, 80);
    item(p, v, "StatusBar", 8, 28);
    v = toolbar_create();
    toolbar_set_title(v, "Toolbar");
    toolbar_set_show_back(v, 1);
    item(p, v, "Toolbar", 62, 56);
    v = tabview_create();
    tabview_add_tab(v, "Um");
    tabview_add_tab(v, "Dois");
    item(p, v, "TabView", 144, 44);
    v = bottomnavigationbar_create();
    bottomnavigationbar_add_item(v, "\xE2\x8C\x82", "Início");
    bottomnavigationbar_add_item(v, "\xE2\x9A\x99", "Ajustes");
    item(p, v, "BottomNavigationBar", 214, 49);
    v = navigationdrawer_create();
    navigationdrawer_set_header(v, "NavigationDrawer");
    navigationdrawer_add_menu_item(v, "Início");
    navigationdrawer_add_menu_item(v, "Ajustes");
    item(p, v, "NavigationDrawer", 300, 200);
}

static void page_visual(void) {
    const uint64_t p = new_page("Visuais");
    uint64_t v = imageview_create();
    view_set_background_color(v, 0xFFE3E6EBu);
    item(p, v, "ImageView (sem imagem)", 8, 80);
    v = badge_create();
    badge_set_text(v, "7");
    label(p, 16, 114, 160, "Badge", 12);
    place(p, v, 16, 136, 32, 24);
    v = circleview_create();
    circleview_set_text(v, "FS");
    view_set_background_color(v, 0xFF2557D6u);
    label(p, 180, 114, 160, "CircleView", 12);
    place(p, v, 180, 136, 64, 64);
    v = progressbar_create();
    progressbar_set_progress(v, 60);
    item(p, v, "ProgressBar", 220, 12);
}

static void page_dialog(void) {
    const uint64_t p = new_page("Alerta");
    const uint64_t v = alertdialog_create();
    alertdialog_set_title(v, "AlertDialog");
    alertdialog_set_message(v, "Uma pergunta ao usuario.");
    alertdialog_set_positive_text(v, "Sim");
    alertdialog_set_negative_text(v, "Nao");
    item(p, v, "AlertDialog", 8, 260);
    alertdialog_show(v);
}

static void page_sheet(void) {
    const uint64_t p = new_page("Painéis");
    uint64_t v = bottomsheet_create();
    bottomsheet_set_title(v, "BottomSheet");
    bottomsheet_add_item(v, "Compartilhar");
    bottomsheet_add_item(v, "Apagar");
    item(p, v, "BottomSheet", 8, 200);
    bottomsheet_show(v);
    v = popupmenu_create();
    popupmenu_add_item(v, "Copiar");
    popupmenu_add_item(v, "Colar");
    item(p, v, "PopupMenu", 240, 90);
}

static void page_notices(void) {
    const uint64_t p = new_page("Avisos");
    uint64_t v = snackbarview_create();
    snackbarview_set_text(v, "Arquivo apagado");
    snackbarview_set_action_text(v, "DESFAZER");
    item(p, v, "Snackbar", 8, 48);
    v = toastview_create();
    toastview_set_text(v, "Salvo");
    item(p, v, "Toast", 86, 40);
    v = tooltip_create();
    tooltip_set_text(v, "Uma dica");
    item(p, v, "Tooltip", 156, 48);
}

int main(int argc, char** argv) {
    window = window_create();
    int connected = 0;
    for (int i = 0; i < 50 && !connected; i++) {
        connected = window_connect(window, argc > 1 ? argv[1] : NULL);
        if (!connected) usleep(100000);
    }
    if (!connected) return 1;
    W = window_width(window);
    H = window_height(window);
    U = W / 360 > 0 ? W / 360 : 1;
    window_set_background(window, 0xF2F2F7);

    page_buttons();
    page_choice();
    page_text();
    page_pickers();
    page_layout();
    page_lists();
    page_navigation();
    page_visual();
    page_dialog();
    page_sheet();
    page_notices();

    title = toolbar_create();
    view_set_background_color(title, 0xFFF2F2F7u);
    view_set_position(title, 0, 32 * U);
    view_set_size(title, W, 40 * U);
    window_add_view(window, title);
    const uint64_t prev = button_create(), next = button_create();
    const uint64_t buttons[2] = {prev, next};
    for (int i = 0; i < 2; i++) {
        button_set_text(buttons[i], i ? "\xE2\x80\xBA" : "\xE2\x80\xB9");
        view_set_background_color(buttons[i], 0xFFFFFFFFu);
        view_set_position(buttons[i], i ? W - 64 * U : 8 * U, 32 * U);
        view_set_size(buttons[i], 56 * U, 40 * U);
        window_add_view(window, buttons[i]);
    }
    view_set_on_click_callback(prev, on_prev, NULL);
    view_set_on_click_callback(next, on_next, NULL);
    show_page(0);

    while (window_step(window, 100)) {}
    window_destroy(window);  // o processo termina aqui; o sistema recolhe as Views
    return 0;
}
