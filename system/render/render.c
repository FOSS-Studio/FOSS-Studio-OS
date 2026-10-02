// render.c
//
// C-pure pixel buffer + font rasterization, no JNI. This replaces the
// old JNI-wrapped version (Java_framework_Canvas_native*) - the core
// logic (rect alpha-blending, stb_truetype glyph rasterization) is
// unchanged from that version, only the calling convention changed.
//
// CHANGES FROM THE JNI VERSION (see chat discussion for the "what did
// we lose / what got better" breakdown):
//   - canvas_width()/canvas_height() are NEW - the JNI version had no
//     equivalent, Canvas.hpp needs them.
//   - canvas_get_pixels() now returns a pointer DIRECTLY into the
//     buffer, not a fresh copy. The JNI version copied on every call
//     (via NewByteArray) because Java needed its own GC-managed copy;
//     translating that literally into C would leak memory every time
//     Window::render() calls this (once per frame), since nothing in
//     Canvas.hpp/Window.hpp ever frees the returned pointer.
//   - malloc/calloc failures now return a 0 handle instead of
//     crashing (matches the 0-is-invalid convention already used by
//     ViewCAPI.cpp's toView()/toHandle()).
//   - Everything else (alpha blending math, font loading/rasterizing
//     via stb_truetype) is intentionally UNCHANGED, including the
//     known quirk that canvas_draw_rect always writes output alpha
//     as 255 regardless of the input alpha - carried over as-is,
//     not "fixed", since we don't know if dds.c depends on that.
//
// STILL NOT TESTED END-TO-END: canvas_load_font/canvas_draw_text need
// a real .ttf on disk to verify - same limitation as before this
// rewrite, this pass doesn't change that.

#define STB_TRUETYPE_IMPLEMENTATION
#include <stdint.h>
#include "stb_truetype.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <setjmp.h>
#include <png.h>

// --- Carregamento de imagem (PNG via libpng) ---------------------------
// Padrão Android/iOS: decodifica uma vez pra RGBA8888 em memória
// (canvas_load_image), desenha por blit quantas vezes for preciso
// (canvas_draw_image). Sem isso, cada frame reabriria e redecodificaria
// o PNG do disco - inviável mesmo num app simples.
//
// Só PNG por enquanto (decisão de escopo) - já é dependência existente
// do projeto (splash.png/png2header), sem custo de lib nova. JPEG/WebP
// ficam de fora até haver necessidade real.

// Máximo de níveis de recorte aninhado - 32 é generoso pra qualquer
// árvore de View real (ScrollView dentro de ScrollView dentro de
// TabView etc. nunca deve chegar nem perto disso).
#define MAX_CLIP_DEPTH 32

// buffer de pixels RGBA, agora com pilha de clip-rect embutida.
// Cada nível guarda um retângulo JÁ INTERSECTADO com o nível anterior
// (ver canvas_push_clip) - então checar visibilidade nunca precisa
// olhar mais que o topo da pilha.
typedef struct {
    unsigned char *data;
    int width;
    int height;
    int clipDepth;
    int32_t clipX[MAX_CLIP_DEPTH];
    int32_t clipY[MAX_CLIP_DEPTH];
    int32_t clipW[MAX_CLIP_DEPTH];
    int32_t clipH[MAX_CLIP_DEPTH];
} RenderBuffer;

// fonte carregada - global/compartilhada entre todos os Canvas,
// igual era no JNI (canvas_load_font não recebe handle).
static stbtt_fontinfo font;
static unsigned char *font_data = NULL;
static int font_loaded = 0;

// Cache de glifo rasterizado. Chave = (codepoint, tamanho arredondado)
// - stbtt_MakeCodepointBitmap era chamado (com calloc novo) TODA VEZ
// que qualquer texto é desenhado, mesmo pro mesmo caractere no mesmo
// tamanho já rasterizado antes. 256 slots, busca linear (o número de
// glifos distintos numa UI real - ícones + alfabeto - fica bem abaixo
// disso na prática).
#define GLYPH_CACHE_SIZE 256
typedef struct {
    int used;
    int codepoint;
    int sizeKey;
    unsigned char *bitmap; // dono: o cache. Nunca é free()ado fora daqui.
    int bw, bh, bx0, by0;
} GlyphCacheEntry;

static GlyphCacheEntry glyphCache[GLYPH_CACHE_SIZE];
// Contador de misses (rasterizações reais) - exposto só pra teste
// conseguir confirmar que o cache está de fato evitando trabalho.
static long glyphCacheMisses = 0;

int32_t canvas_debug_glyph_cache_misses(void) { return (int32_t)glyphCacheMisses; }

// CRÍTICO: precisa ser chamado sempre que a fonte global troca
// (dentro de canvas_load_font), senão glifos cacheados da fonte
// antiga vazariam visualmente pra fonte nova - o cache não sabe a
// qual fonte um bitmap pertence, só (codepoint, tamanho).
static void clear_glyph_cache(void) {
    for (int i = 0; i < GLYPH_CACHE_SIZE; i++) {
        if (glyphCache[i].used) {
            free(glyphCache[i].bitmap);
            glyphCache[i].used = 0;
        }
    }
}

static GlyphCacheEntry* find_glyph(int codepoint, int sizeKey) {
    for (int i = 0; i < GLYPH_CACHE_SIZE; i++) {
        if (glyphCache[i].used && glyphCache[i].codepoint == codepoint &&
            glyphCache[i].sizeKey == sizeKey) {
            return &glyphCache[i];
        }
    }
    return NULL;
}

// Insere um bitmap recém-rasterizado no cache, tomando posse dele
// (o chamador NÃO deve free() esse ponteiro depois). Usa o primeiro
// slot livre; se o cache já estiver cheio, evict round-robin - simples
// e suficiente pro tamanho de working-set esperado.
static void cache_glyph(int codepoint, int sizeKey, unsigned char *bitmap,
                         int bw, int bh, int bx0, int by0) {
    int slot = -1;
    for (int i = 0; i < GLYPH_CACHE_SIZE; i++) {
        if (!glyphCache[i].used) { slot = i; break; }
    }
    if (slot < 0) {
        static int evictCursor = 0;
        slot = evictCursor;
        evictCursor = (evictCursor + 1) % GLYPH_CACHE_SIZE;
        if (glyphCache[slot].used) free(glyphCache[slot].bitmap);
    }
    glyphCache[slot].used = 1;
    glyphCache[slot].codepoint = codepoint;
    glyphCache[slot].sizeKey = sizeKey;
    glyphCache[slot].bitmap = bitmap;
    glyphCache[slot].bw = bw;
    glyphCache[slot].bh = bh;
    glyphCache[slot].bx0 = bx0;
    glyphCache[slot].by0 = by0;
}

uint64_t canvas_create(int32_t width, int32_t height) {
    RenderBuffer *buf = (RenderBuffer*)malloc(sizeof(RenderBuffer));
    if (!buf) return 0;
    buf->width = width;
    buf->height = height;
    buf->clipDepth = 0;
    buf->data = (unsigned char*)calloc((size_t)width * (size_t)height * 4, 1);
    if (!buf->data) {
        free(buf);
        return 0;
    }
    return (uint64_t)(intptr_t)buf;
}

void canvas_destroy(uint64_t handle) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (buf) {
        free(buf->data);
        free(buf);
    }
}

// Retorna ponteiro DIRETO pro buffer interno (não é cópia) - ver nota
// no topo do arquivo sobre por que isso mudou em relação ao JNI.
unsigned char* canvas_get_pixels(uint64_t handle, int32_t* outSize) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf) {
        if (outSize) *outSize = 0;
        return NULL;
    }
    if (outSize) *outSize = buf->width * buf->height * 4;
    return buf->data;
}

int32_t canvas_width(uint64_t handle) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    return buf ? buf->width : 0;
}

int32_t canvas_height(uint64_t handle) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    return buf ? buf->height : 0;
}

int32_t canvas_load_font(const char* path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    unsigned char *new_data = (unsigned char*)malloc((size_t)size);
    if (!new_data) {
        fclose(f);
        return 0;
    }

    size_t read = fread(new_data, 1, (size_t)size, f);
    fclose(f);
    if (read != (size_t)size) {
        free(new_data);
        return 0;
    }

    if (font_data) free(font_data);
    font_data = new_data;

    stbtt_InitFont(&font, font_data, 0);
    font_loaded = 1;
    // CRÍTICO: a fonte é estado global (uma stbtt_fontinfo só) - sem
    // isso, glifos cacheados da fonte antiga vazariam pra fonte nova
    // até o processo reiniciar.
    clear_glyph_cache();
    return 1;
}

// Empilha um novo clip-rect, já intersectado com o clip atual (se
// houver algum). Isso é o que garante que checar visibilidade só
// precisa olhar o topo da pilha - nunca precisa "caminhar" por todos
// os níveis. Silenciosamente ignora overflow (>MAX_CLIP_DEPTH) em vez
// de crashar - uma árvore de View patológica não deveria derrubar o
// compositor inteiro.
void canvas_push_clip(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf) return;
    if (buf->clipDepth >= MAX_CLIP_DEPTH) return;

    int32_t nx0 = x, ny0 = y, nx1 = x + w, ny1 = y + h;
    if (buf->clipDepth > 0) {
        int32_t d = buf->clipDepth - 1;
        int32_t cx0 = buf->clipX[d], cy0 = buf->clipY[d];
        int32_t cx1 = cx0 + buf->clipW[d], cy1 = cy0 + buf->clipH[d];
        if (nx0 < cx0) nx0 = cx0;
        if (ny0 < cy0) ny0 = cy0;
        if (nx1 > cx1) nx1 = cx1;
        if (ny1 > cy1) ny1 = cy1;
    }
    if (nx1 < nx0) nx1 = nx0; // interseção vazia - w/h vira 0, não negativo
    if (ny1 < ny0) ny1 = ny0;

    buf->clipX[buf->clipDepth] = nx0;
    buf->clipY[buf->clipDepth] = ny0;
    buf->clipW[buf->clipDepth] = nx1 - nx0;
    buf->clipH[buf->clipDepth] = ny1 - ny0;
    buf->clipDepth++;
}

// Desempilha um nível de clip. Não faz nada se a pilha já está vazia
// (pop sem push correspondente é um bug do chamador, mas não deveria
// crashar o renderer por isso).
void canvas_pop_clip(uint64_t handle) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || buf->clipDepth <= 0) return;
    buf->clipDepth--;
}

// Checa se o pixel (px,py) deveria realmente ser escrito: dentro dos
// limites do canvas E (se houver clip ativo) dentro do clip-rect do
// topo da pilha. Usado no LOOP INTERNO de todas as funções de desenho
// - substitui os checks manuais de bounds que existiam antes.
static int pixel_visible(RenderBuffer *buf, int32_t px, int32_t py) {
    if (px < 0 || px >= buf->width || py < 0 || py >= buf->height) return 0;
    if (buf->clipDepth > 0) {
        int32_t d = buf->clipDepth - 1;
        int32_t cx = buf->clipX[d], cy = buf->clipY[d];
        int32_t cw = buf->clipW[d], ch = buf->clipH[d];
        if (px < cx || px >= cx + cw || py < cy || py >= cy + ch) return 0;
    }
    return 1;
}

// Rejeição antecipada por caixa delimitadora: testa se a bounding box
// (x,y,w,h) de uma forma TEM ALGUMA CHANCE de produzir pixel visível
// (intersecta o canvas E o clip atual). É deliberadamente conservador
// - "talvez visível", não "com certeza visível" - então um retângulo
// que corta a borda do clip ainda passa (correto: parte dele deve
// aparecer). Só corta o caso claro de "totalmente fora", evitando
// iterar o loop pixel-a-pixel inteiro pra formas fora de tela/recorte
// (o caso comum quando um item de ScrollView rolou pra fora da vista).
static int box_maybe_visible(RenderBuffer *buf, int32_t x, int32_t y, int32_t w, int32_t h) {
    if (w <= 0 || h <= 0) return 0;
    int32_t bx0 = x, by0 = y, bx1 = x + w, by1 = y + h;
    if (bx1 <= 0 || by1 <= 0 || bx0 >= buf->width || by0 >= buf->height) return 0;
    if (buf->clipDepth > 0) {
        int32_t d = buf->clipDepth - 1;
        int32_t cx = buf->clipX[d], cy = buf->clipY[d];
        int32_t cw = buf->clipW[d], ch = buf->clipH[d];
        if (bx1 <= cx || by1 <= cy || bx0 >= cx + cw || by0 >= cy + ch) return 0;
    }
    return 1;
}

void canvas_draw_rect(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                       int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf) return;
    if (!box_maybe_visible(buf, x, y, w, h)) return;

    for (int32_t py = y; py < y + h; py++) {
        for (int32_t px = x; px < x + w; px++) {
            if (!pixel_visible(buf, px, py)) continue;
            int32_t idx = (py * buf->width + px) * 4;
            if (a == 255) {
                // caminho rápido: com sa=255,da=0 a matemática de blend
                // abaixo simplifica exatamente pra (r,g,b,255), sem
                // perda de arredondamento - só pula a conta.
                buf->data[idx+0] = (unsigned char)r;
                buf->data[idx+1] = (unsigned char)g;
                buf->data[idx+2] = (unsigned char)b;
                buf->data[idx+3] = 255;
            } else {
                // alpha blending - mesma matemática do JNI original,
                // incluindo o alpha de saída fixo em 255 (ver nota no topo).
                int32_t sa = a;
                int32_t da = 255 - sa;
                buf->data[idx+0] = (unsigned char)((r * sa + buf->data[idx+0] * da) / 255);
                buf->data[idx+1] = (unsigned char)((g * sa + buf->data[idx+1] * da) / 255);
                buf->data[idx+2] = (unsigned char)((b * sa + buf->data[idx+2] * da) / 255);
                buf->data[idx+3] = 255;
            }
        }
    }
}

// Returns 1 if local point (lx,ly) is inside a rounded rect of size
// (w,h) with corner radius `radius`, 0 otherwise. Local coords means
// (0,0) is the rect's own top-left - caller offsets by x,y separately.
// Shared by both the filled and stroke variants below so the corner
// math only lives in one place.
static int point_in_round_rect(int32_t lx, int32_t ly, int32_t w, int32_t h, int32_t radius) {
    if (lx < 0 || ly < 0 || lx >= w || ly >= h) return 0;
    if (radius <= 0) return 1;

    int32_t cx = -1, cy = -1; // corner circle center, in local coords
    if (lx < radius && ly < radius)                 { cx = radius;     cy = radius; }
    else if (lx >= w - radius && ly < radius)        { cx = w-radius-1; cy = radius; }
    else if (lx < radius && ly >= h - radius)         { cx = radius;     cy = h-radius-1; }
    else if (lx >= w - radius && ly >= h - radius)    { cx = w-radius-1; cy = h-radius-1; }

    if (cx >= 0) {
        int32_t dx = lx - cx, dy = ly - cy;
        return (dx*dx + dy*dy) <= radius*radius;
    }
    return 1; // outside all four corner boxes = inside the "cross" area of the rect
}

// Filled rounded rectangle. NOT present in the original JNI version at
// all (checked: no drawRoundRect equivalent existed anywhere before
// this) - added because CheckBox (and likely Switch/Chip/CardView/
// ToggleButton/RadioButton later) need it; Paint.java's Style enum
// (FILL/STROKE/FILL_AND_STROKE) was already anticipating this
// capability, it just was never wired up to a real implementation.
void canvas_draw_round_rect(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                             int32_t radius, int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf) return;
    if (radius < 0) radius = 0;
    int32_t maxRadius = (w < h ? w : h) / 2;
    if (radius > maxRadius) radius = maxRadius;
    if (!box_maybe_visible(buf, x, y, w, h)) return;

    for (int32_t py = y; py < y + h; py++) {
        for (int32_t px = x; px < x + w; px++) {
            if (!pixel_visible(buf, px, py)) continue;
            if (!point_in_round_rect(px - x, py - y, w, h, radius)) continue;

            int32_t idx = (py * buf->width + px) * 4;
            if (a == 255) {
                buf->data[idx+0] = (unsigned char)r;
                buf->data[idx+1] = (unsigned char)g;
                buf->data[idx+2] = (unsigned char)b;
                buf->data[idx+3] = 255;
            } else {
                int32_t sa = a, da = 255 - sa;
                buf->data[idx+0] = (unsigned char)((r * sa + buf->data[idx+0] * da) / 255);
                buf->data[idx+1] = (unsigned char)((g * sa + buf->data[idx+1] * da) / 255);
                buf->data[idx+2] = (unsigned char)((b * sa + buf->data[idx+2] * da) / 255);
                buf->data[idx+3] = 255;
            }
        }
    }
}

// Stroke-only (outline) rounded rectangle - paints pixels inside the
// OUTER rounded rect but NOT inside an INNER rounded rect inset by
// strokeWidth on every side. No strokeWidth field exists anywhere in
// the original Paint.java, so there's no "correct" value to match -
// callers pick what looks right (CheckBoxCAPI uses 2px as a
// reasonable default for a small checkbox border).
void canvas_draw_round_rect_stroke(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                                    int32_t radius, int32_t strokeWidth,
                                    int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf) return;
    if (radius < 0) radius = 0;
    if (strokeWidth < 1) strokeWidth = 1;
    int32_t maxRadius = (w < h ? w : h) / 2;
    if (radius > maxRadius) radius = maxRadius;
    int32_t innerRadius = radius - strokeWidth;
    if (innerRadius < 0) innerRadius = 0;
    if (!box_maybe_visible(buf, x, y, w, h)) return;

    for (int32_t py = y; py < y + h; py++) {
        for (int32_t px = x; px < x + w; px++) {
            if (!pixel_visible(buf, px, py)) continue;
            int32_t lx = px - x, ly = py - y;
            if (!point_in_round_rect(lx, ly, w, h, radius)) continue;

            int32_t iw = w - 2 * strokeWidth, ih = h - 2 * strokeWidth;
            if (iw > 0 && ih > 0 &&
                point_in_round_rect(lx - strokeWidth, ly - strokeWidth, iw, ih, innerRadius)) {
                continue; // inside the inner cutout - this is the "hole", skip it
            }

            // sem fast-path aqui: esta é uma função de STROKE, não uma
            // das "3 de preenchimento sólido" (rect/round_rect/circle)
            // que a otimização visa.
            int32_t idx = (py * buf->width + px) * 4;
            int32_t sa = a, da = 255 - sa;
            buf->data[idx+0] = (unsigned char)((r * sa + buf->data[idx+0] * da) / 255);
            buf->data[idx+1] = (unsigned char)((g * sa + buf->data[idx+1] * da) / 255);
            buf->data[idx+2] = (unsigned char)((b * sa + buf->data[idx+2] * da) / 255);
            buf->data[idx+3] = 255;
        }
    }
}

// Filled circle - like canvas_draw_round_rect, this never existed
// anywhere before (not even the JNI version). Needed by Badge,
// CircleView, FloatingActionButton, RadioButton, SeekBar's thumb,
// DatePicker's selected-day marker, ViewPager's page dots.
void canvas_draw_circle(uint64_t handle, int32_t cx, int32_t cy, int32_t radius,
                         int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || radius <= 0) return;
    if (!box_maybe_visible(buf, cx - radius, cy - radius, radius * 2 + 1, radius * 2 + 1)) return;

    for (int32_t py = cy - radius; py <= cy + radius; py++) {
        for (int32_t px = cx - radius; px <= cx + radius; px++) {
            if (!pixel_visible(buf, px, py)) continue;
            int32_t dx = px - cx, dy = py - cy;
            if (dx*dx + dy*dy > radius*radius) continue;

            int32_t idx = (py * buf->width + px) * 4;
            if (a == 255) {
                buf->data[idx+0] = (unsigned char)r;
                buf->data[idx+1] = (unsigned char)g;
                buf->data[idx+2] = (unsigned char)b;
                buf->data[idx+3] = 255;
            } else {
                int32_t sa = a, da = 255 - sa;
                buf->data[idx+0] = (unsigned char)((r * sa + buf->data[idx+0] * da) / 255);
                buf->data[idx+1] = (unsigned char)((g * sa + buf->data[idx+1] * da) / 255);
                buf->data[idx+2] = (unsigned char)((b * sa + buf->data[idx+2] * da) / 255);
                buf->data[idx+3] = 255;
            }
        }
    }
}

// Stroke-only (ring) circle - same "outer minus inner" technique as
// canvas_draw_round_rect_stroke. Needed by RadioButton's outer ring,
// CircleView's optional border.
void canvas_draw_circle_stroke(uint64_t handle, int32_t cx, int32_t cy, int32_t radius,
                                int32_t strokeWidth, int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || radius <= 0) return;
    if (strokeWidth < 1) strokeWidth = 1;
    int32_t innerRadius = radius - strokeWidth;
    if (innerRadius < 0) innerRadius = 0;
    if (!box_maybe_visible(buf, cx - radius, cy - radius, radius * 2 + 1, radius * 2 + 1)) return;

    for (int32_t py = cy - radius; py <= cy + radius; py++) {
        for (int32_t px = cx - radius; px <= cx + radius; px++) {
            if (!pixel_visible(buf, px, py)) continue;
            int32_t dx = px - cx, dy = py - cy;
            int32_t distSq = dx*dx + dy*dy;
            if (distSq > radius*radius) continue;
            if (distSq < innerRadius*innerRadius) continue; // inside the hole

            // sem fast-path: função de STROKE, fora do escopo da otimização.
            int32_t idx = (py * buf->width + px) * 4;
            int32_t sa = a, da = 255 - sa;
            buf->data[idx+0] = (unsigned char)((r * sa + buf->data[idx+0] * da) / 255);
            buf->data[idx+1] = (unsigned char)((g * sa + buf->data[idx+1] * da) / 255);
            buf->data[idx+2] = (unsigned char)((b * sa + buf->data[idx+2] * da) / 255);
            buf->data[idx+3] = 255;
        }
    }
}

// Decodes one UTF-8 codepoint starting at s[i], advances *i past it,
// returns the decoded codepoint. Falls back to treating the byte as
// a raw Latin-1 codepoint on malformed input rather than crashing -
// canvas_draw_text used to hand raw bytes straight to stb_truetype,
// which silently corrupts any component using a multi-byte symbol
// (▼ ▶ ✕ ★ ⌕ 🖼 ← ▲ ▐ are all outside ASCII, all multi-byte in UTF-8).
static int decode_utf8_codepoint(const unsigned char* s, int* i) {
    unsigned char c = s[*i];
    if (c < 0x80) { (*i)++; return c; }
    if ((c & 0xE0) == 0xC0 && s[*i+1]) {
        int cp = ((c & 0x1F) << 6) | (s[*i+1] & 0x3F);
        *i += 2; return cp;
    }
    if ((c & 0xF0) == 0xE0 && s[*i+1] && s[*i+2]) {
        int cp = ((c & 0x0F) << 12) | ((s[*i+1] & 0x3F) << 6) | (s[*i+2] & 0x3F);
        *i += 3; return cp;
    }
    if ((c & 0xF8) == 0xF0 && s[*i+1] && s[*i+2] && s[*i+3]) {
        int cp = ((c & 0x07) << 18) | ((s[*i+1] & 0x3F) << 12) | ((s[*i+2] & 0x3F) << 6) | (s[*i+3] & 0x3F);
        *i += 4; return cp;
    }
    (*i)++; return c; // malformed - fall back to raw byte, don't crash
}

void canvas_draw_text(uint64_t handle, const char* text,
                       int32_t x, int32_t y, float size,
                       int32_t r, int32_t g, int32_t b) {
    if (!font_loaded) return;
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || !text) return;

    float scale = stbtt_ScaleForPixelHeight(&font, size);
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &lineGap);
    int baseline = y + (int)(ascent * scale);
    int sizeKey = (int)(size + 0.5f);

    int cx = x;
    const unsigned char* utext = (const unsigned char*)text;
    int i = 0;
    while (utext[i]) {
        int codepoint = decode_utf8_codepoint(utext, &i);

        int advance, lsb;
        stbtt_GetCodepointHMetrics(&font, codepoint, &advance, &lsb);

        int bx0, by0, bw, bh;
        unsigned char *bitmap;

        GlyphCacheEntry *cached = find_glyph(codepoint, sizeKey);
        if (cached) {
            bx0 = cached->bx0; by0 = cached->by0;
            bw = cached->bw; bh = cached->bh;
            bitmap = cached->bitmap;
        } else {
            int bx1, by1;
            stbtt_GetCodepointBitmapBox(&font, codepoint, scale, scale, &bx0, &by0, &bx1, &by1);
            bw = bx1 - bx0;
            bh = by1 - by0;
            bitmap = NULL;
            if (bw > 0 && bh > 0) {
                bitmap = (unsigned char*)calloc((size_t)bw * (size_t)bh, 1);
                if (bitmap) {
                    stbtt_MakeCodepointBitmap(&font, bitmap, bw, bh, bw, scale, scale, codepoint);
                    glyphCacheMisses++;
                    cache_glyph(codepoint, sizeKey, bitmap, bw, bh, bx0, by0);
                }
            }
        }

        if (bitmap && bw > 0 && bh > 0) {
            for (int py = 0; py < bh; py++) {
                for (int px = 0; px < bw; px++) {
                    int fx = cx + bx0 + px;
                    int fy = baseline + by0 + py;
                    if (!pixel_visible(buf, fx, fy)) continue;
                    int alpha = bitmap[py * bw + px];
                    if (alpha == 0) continue;
                    int idx = (fy * buf->width + fx) * 4;
                    buf->data[idx+0] = (unsigned char)((r * alpha + buf->data[idx+0] * (255-alpha)) / 255);
                    buf->data[idx+1] = (unsigned char)((g * alpha + buf->data[idx+1] * (255-alpha)) / 255);
                    buf->data[idx+2] = (unsigned char)((b * alpha + buf->data[idx+2] * (255-alpha)) / 255);
                    buf->data[idx+3] = 255;
                }
            }
            // NÃO faz free(bitmap) aqui - ou já era dono do cache (hit),
            // ou acabou de ser entregue ao cache via cache_glyph (miss).
        }
        cx += (int)(advance * scale);
    }
}

// Imagem decodificada, sempre normalizada pra RGBA8888 - único formato
// suportado em todo o pipeline (Canvas, dds.c, protocolo de wire).
typedef struct {
    unsigned char *data; // RGBA8888, width*height*4 bytes
    int width;
    int height;
} ImageBuffer;

// Carrega um PNG do disco e decodifica pra RGBA8888 em memória.
// Retorna 0 (handle inválido) em qualquer falha - arquivo inexistente,
// não é PNG, corrompido, ou sem memória - nunca crasha.
uint64_t canvas_load_image(const char* path) {
    if (!path) return 0;
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;

    unsigned char sig[8];
    if (fread(sig, 1, 8, fp) != 8 || png_sig_cmp(sig, 0, 8) != 0) {
        fclose(fp);
        return 0;
    }

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) { fclose(fp); return 0; }
    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); fclose(fp); return 0; }

    unsigned char **rows = NULL;
    unsigned char *pixels = NULL;

    // setjmp/png_jmpbuf: é assim que libpng sinaliza erro (longjmp lá
    // de dentro, em vez de retornar código de erro) - qualquer falha
    // durante a decodificação (PNG corrompido no meio, out-of-memory
    // interno da lib) cai aqui em vez de propagar exceção C++ ou
    // crashar. rows/pixels são liberados se já tiverem sido alocados.
    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        free(rows);
        free(pixels);
        fclose(fp);
        return 0;
    }

    png_init_io(png, fp);
    png_set_sig_bytes(png, 8);
    png_read_info(png, info);

    png_uint_32 width = png_get_image_width(png, info);
    png_uint_32 height = png_get_image_height(png, info);
    int colorType = png_get_color_type(png, info);
    int bitDepth = png_get_bit_depth(png, info);

    // Normalização pra RGBA8888, cobrindo todo tipo de PNG de entrada:
    if (bitDepth == 16) png_set_strip_16(png);
    if (colorType == PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
    if (colorType == PNG_COLOR_TYPE_GRAY && bitDepth < 8) png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS)) png_set_tRNS_to_alpha(png);
    if (colorType == PNG_COLOR_TYPE_GRAY || colorType == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);
    if (colorType == PNG_COLOR_TYPE_RGB || colorType == PNG_COLOR_TYPE_GRAY ||
        colorType == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);

    png_read_update_info(png, info);

    pixels = (unsigned char*)malloc((size_t)width * (size_t)height * 4);
    if (!pixels) longjmp(png_jmpbuf(png), 1);

    rows = (unsigned char**)malloc(sizeof(unsigned char*) * height);
    if (!rows) longjmp(png_jmpbuf(png), 1);

    for (png_uint_32 i = 0; i < height; i++) {
        rows[i] = pixels + (size_t)i * width * 4;
    }

    png_read_image(png, rows);

    free(rows);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);

    ImageBuffer *img = (ImageBuffer*)malloc(sizeof(ImageBuffer));
    if (!img) { free(pixels); return 0; }
    img->data = pixels;
    img->width = (int)width;
    img->height = (int)height;
    return (uint64_t)(intptr_t)img;
}

void canvas_destroy_image(uint64_t handle) {
    ImageBuffer *img = (ImageBuffer*)(intptr_t)handle;
    if (img) {
        free(img->data);
        free(img);
    }
}

int32_t canvas_image_width(uint64_t handle) {
    ImageBuffer *img = (ImageBuffer*)(intptr_t)handle;
    return img ? img->width : 0;
}

int32_t canvas_image_height(uint64_t handle) {
    ImageBuffer *img = (ImageBuffer*)(intptr_t)handle;
    return img ? img->height : 0;
}

// Desenha a imagem na caixa (x,y,w,h), com 3 modos de escala:
//   0 = stretch - preenche a caixa exatamente, ignora aspect ratio
//   1 = fit     - cabe inteira dentro da caixa, sem cortar (letterbox)
//   2 = fill    - cobre a caixa inteira, excesso é cortado
// O corte do modo "fill" reaproveita canvas_push_clip/pop_clip (já
// testado) em vez de lógica de corte própria - menos código, um único
// lugar pra manter a matemática de "o que é visível" correta.
void canvas_draw_image(uint64_t canvasHandle, uint64_t imageHandle,
                        int32_t x, int32_t y, int32_t w, int32_t h,
                        int32_t scaleMode) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)canvasHandle;
    ImageBuffer *img = (ImageBuffer*)(intptr_t)imageHandle;
    if (!buf || !img || img->width <= 0 || img->height <= 0 || w <= 0 || h <= 0) return;

    float scaleW = (float)w / (float)img->width;
    float scaleH = (float)h / (float)img->height;

    int32_t destX, destY, destW, destH;
    int useClip = 0;

    if (scaleMode == 1) { // fit
        float scale = scaleW < scaleH ? scaleW : scaleH;
        destW = (int32_t)(img->width * scale);
        destH = (int32_t)(img->height * scale);
        destX = x + (w - destW) / 2;
        destY = y + (h - destH) / 2;
    } else if (scaleMode == 2) { // fill
        float scale = scaleW > scaleH ? scaleW : scaleH;
        destW = (int32_t)(img->width * scale);
        destH = (int32_t)(img->height * scale);
        destX = x + (w - destW) / 2;
        destY = y + (h - destH) / 2;
        useClip = 1;
    } else { // stretch (0 ou qualquer valor não reconhecido - default seguro)
        destX = x; destY = y; destW = w; destH = h;
    }

    if (destW <= 0 || destH <= 0) return;

    if (useClip) {
        // early-exit contra a caixa VISÍVEL (x,y,w,h), não contra o
        // retângulo de destino escalado (que pode ser bem maior).
        if (!box_maybe_visible(buf, x, y, w, h)) return;
        canvas_push_clip(canvasHandle, x, y, w, h);
    } else {
        if (!box_maybe_visible(buf, destX, destY, destW, destH)) {
            return;
        }
    }

    for (int32_t py = destY; py < destY + destH; py++) {
        for (int32_t px = destX; px < destX + destW; px++) {
            if (!pixel_visible(buf, px, py)) continue;

            int32_t srcX = (int32_t)(((float)(px - destX) / (float)destW) * img->width);
            int32_t srcY = (int32_t)(((float)(py - destY) / (float)destH) * img->height);
            if (srcX < 0) srcX = 0;
            if (srcX >= img->width) srcX = img->width - 1;
            if (srcY < 0) srcY = 0;
            if (srcY >= img->height) srcY = img->height - 1;

            int32_t srcIdx = (srcY * img->width + srcX) * 4;
            int32_t sr = img->data[srcIdx+0];
            int32_t sg = img->data[srcIdx+1];
            int32_t sb = img->data[srcIdx+2];
            int32_t sa = img->data[srcIdx+3];

            if (sa == 0) continue; // totalmente transparente - nada a fazer

            int32_t idx = (py * buf->width + px) * 4;
            if (sa == 255) {
                buf->data[idx+0] = (unsigned char)sr;
                buf->data[idx+1] = (unsigned char)sg;
                buf->data[idx+2] = (unsigned char)sb;
                buf->data[idx+3] = 255;
            } else {
                int32_t da = 255 - sa;
                buf->data[idx+0] = (unsigned char)((sr * sa + buf->data[idx+0] * da) / 255);
                buf->data[idx+1] = (unsigned char)((sg * sa + buf->data[idx+1] * da) / 255);
                buf->data[idx+2] = (unsigned char)((sb * sa + buf->data[idx+2] * da) / 255);
                buf->data[idx+3] = 255;
            }
        }
    }

    if (useClip) {
        canvas_pop_clip(canvasHandle);
    }
}
