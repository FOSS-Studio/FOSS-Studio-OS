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
//   - The canvas is premultiplied BGRA (what the DDS takes). Colors passed in
//     are straight alpha; blend_px() is the only place that writes pixels.
//     Loaded images stay straight RGBA and are converted when drawn.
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
#include <math.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"

// --- Carregamento de imagem (PNG via libpng) ---------------------------
// Padrão Android/iOS: decodifica uma vez pra RGBA8888 em memória
// (canvas_load_image), desenha por blit quantas vezes for preciso
// (canvas_draw_image). Sem isso, cada frame reabriria e redecodificaria
// o PNG do disco - inviável mesmo num app simples.
//
// So PNG por enquanto (decisao de escopo).

// Máximo de níveis de recorte aninhado - 32 é generoso pra qualquer
// árvore de View real (ScrollView dentro de ScrollView dentro de
// TabView etc. nunca deve chegar nem perto disso).
#define MAX_CLIP_DEPTH 32

// buffer de pixels BGRA pre-multiplicado, com pilha de clip-rect embutida.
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

// Mistura "source over" de uma cor de alpha reto (r,g,b,a) sobre um pixel do canvas, que fica em
// BGRA pre-multiplicado, o formato do DDS (docs/protocolo-dds.md).
static void blend_px(unsigned char *p, int32_t r, int32_t g, int32_t b, int32_t a) {
    if (a <= 0) return;
    if (a >= 255) {
        p[0] = (unsigned char)b;
        p[1] = (unsigned char)g;
        p[2] = (unsigned char)r;
        p[3] = 255;
        return;
    }
    int32_t inv = 255 - a;
    p[0] = (unsigned char)((b * a + p[0] * inv + 127) / 255);
    p[1] = (unsigned char)((g * a + p[1] * inv + 127) / 255);
    p[2] = (unsigned char)((r * a + p[2] * inv + 127) / 255);
    p[3] = (unsigned char)(a + (p[3] * inv + 127) / 255);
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
            blend_px(buf->data + idx, r, g, b, a);
        }
    }
}

// Cobertura (0..1) do pixel (lx,ly) num retangulo w x h de cantos redondos: a borda curva sai suave.
static float round_cov(int32_t lx, int32_t ly, int32_t w, int32_t h, int32_t radius) {
    if (lx < 0 || ly < 0 || lx >= w || ly >= h) return 0.0f;
    float qx = fabsf(lx + 0.5f - w * 0.5f) - (w * 0.5f - radius);
    float qy = fabsf(ly + 0.5f - h * 0.5f) - (h * 0.5f - radius);
    if (qx <= 0.0f || qy <= 0.0f) return 1.0f;
    float c = 0.5f - (sqrtf(qx * qx + qy * qy) - radius);
    return c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
}

static float disc_cov(int32_t dx, int32_t dy, int32_t radius) {
    float c = radius + 1.0f - sqrtf((float)(dx * dx + dy * dy));
    return c < 0.0f ? 0.0f : (c > 1.0f ? 1.0f : c);
}

static void put_cov(RenderBuffer *buf, int32_t px, int32_t py, int32_t r, int32_t g, int32_t b,
                    int32_t a, float cov) {
    if (cov <= 0.0f || !pixel_visible(buf, px, py)) return;
    blend_px(buf->data + (py * buf->width + px) * 4, r, g, b, (int32_t)(a * cov + 0.5f));
}

static int32_t clamp_radius(int32_t radius, int32_t w, int32_t h) {
    int32_t max = (w < h ? w : h) / 2;
    if (radius > max) radius = max;
    return radius < 0 ? 0 : radius;
}

void canvas_draw_round_rect(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                             int32_t radius, int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || !box_maybe_visible(buf, x, y, w, h)) return;
    radius = clamp_radius(radius, w, h);
    for (int32_t py = y; py < y + h; py++)
        for (int32_t px = x; px < x + w; px++)
            put_cov(buf, px, py, r, g, b, a, round_cov(px - x, py - y, w, h, radius));
}

// Contorno: o de fora menos o de dentro.
void canvas_draw_round_rect_stroke(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                                    int32_t radius, int32_t strokeWidth,
                                    int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || !box_maybe_visible(buf, x, y, w, h)) return;
    if (strokeWidth < 1) strokeWidth = 1;
    radius = clamp_radius(radius, w, h);
    const int32_t iw = w - 2 * strokeWidth, ih = h - 2 * strokeWidth;
    const int32_t ir = clamp_radius(radius - strokeWidth, iw, ih);
    for (int32_t py = y; py < y + h; py++)
        for (int32_t px = x; px < x + w; px++) {
            float cov = round_cov(px - x, py - y, w, h, radius);
            if (iw > 0 && ih > 0)
                cov -= round_cov(px - x - strokeWidth, py - y - strokeWidth, iw, ih, ir);
            put_cov(buf, px, py, r, g, b, a, cov);
        }
}

void canvas_draw_circle(uint64_t handle, int32_t cx, int32_t cy, int32_t radius,
                         int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || radius <= 0) return;
    if (!box_maybe_visible(buf, cx - radius, cy - radius, radius * 2 + 1, radius * 2 + 1)) return;
    for (int32_t py = cy - radius; py <= cy + radius; py++)
        for (int32_t px = cx - radius; px <= cx + radius; px++)
            put_cov(buf, px, py, r, g, b, a, disc_cov(px - cx, py - cy, radius));
}

void canvas_draw_circle_stroke(uint64_t handle, int32_t cx, int32_t cy, int32_t radius,
                                int32_t strokeWidth, int32_t r, int32_t g, int32_t b, int32_t a) {
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || radius <= 0) return;
    if (strokeWidth < 1) strokeWidth = 1;
    const int32_t inner = radius - strokeWidth;
    if (!box_maybe_visible(buf, cx - radius, cy - radius, radius * 2 + 1, radius * 2 + 1)) return;
    for (int32_t py = cy - radius; py <= cy + radius; py++)
        for (int32_t px = cx - radius; px <= cx + radius; px++) {
            float cov = disc_cov(px - cx, py - cy, radius);
            if (inner > 0) cov -= disc_cov(px - cx, py - cy, inner);
            put_cov(buf, px, py, r, g, b, a, cov);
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

// Faces alem da principal: 1 = semibold, 2 = reserva para os simbolos que a principal nao tem.
static stbtt_fontinfo extra[2];
static unsigned char *extra_data[2] = {NULL, NULL};

int32_t canvas_load_face(int32_t slot, const char* path) {
    if (slot < 1 || slot > 2 || !path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *data = size > 0 ? (unsigned char*)malloc((size_t)size) : NULL;
    int ok = data && fread(data, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    if (ok) ok = stbtt_InitFont(&extra[slot - 1], data, 0);
    if (!ok) { free(data); return 0; }
    free(extra_data[slot - 1]);
    extra_data[slot - 1] = data;
    clear_glyph_cache();
    return 1;
}

static const stbtt_fontinfo* pick_face(int codepoint, int bold, int *face) {
    *face = bold && extra_data[0] ? 1 : 0;
    const stbtt_fontinfo *f = *face ? &extra[0] : &font;
    if (extra_data[1] && !stbtt_FindGlyphIndex(f, codepoint) && stbtt_FindGlyphIndex(&extra[1], codepoint)) {
        *face = 2;
        f = &extra[1];
    }
    return f;
}

// Anda a caneta em fracao de pixel, com kerning: arredondar letra por letra deixava o texto irregular.
static float advance_of(const stbtt_fontinfo *f, int codepoint, int next, float size) {
    int advance, lsb;
    stbtt_GetCodepointHMetrics(f, codepoint, &advance, &lsb);
    if (next) advance += stbtt_GetCodepointKernAdvance(f, codepoint, next);
    return advance * stbtt_ScaleForPixelHeight(f, size);
}

static int peek(const unsigned char* u, int i) { return u[i] ? decode_utf8_codepoint(u, &i) : 0; }

static int32_t measure(const char* text, float size, int bold) {
    if (!font_loaded || !text) return 0;
    const unsigned char* u = (const unsigned char*)text;
    int i = 0, face;
    float width = 0;
    while (u[i]) {
        const int cp = decode_utf8_codepoint(u, &i);
        width += advance_of(pick_face(cp, bold, &face), cp, peek(u, i), size);
    }
    return (int32_t)(width + 0.5f);
}

static void draw_text(uint64_t handle, const char* text, int32_t x, int32_t y, float size,
                      int32_t r, int32_t g, int32_t b, int bold) {
    if (!font_loaded) return;
    RenderBuffer *buf = (RenderBuffer*)(intptr_t)handle;
    if (!buf || !text) return;

    // a linha de base sai da fonte principal, para os simbolos da reserva nao pularem
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &lineGap);
    int baseline = y + (int)(ascent * stbtt_ScaleForPixelHeight(&font, size) + 0.5f);
    int sizeKey = (int)(size + 0.5f);

    float pen = (float)x;
    const unsigned char* utext = (const unsigned char*)text;
    int i = 0;
    while (utext[i]) {
        int codepoint = decode_utf8_codepoint(utext, &i), face;
        const stbtt_fontinfo *f = pick_face(codepoint, bold, &face);
        const float scale = stbtt_ScaleForPixelHeight(f, size);
        const int key = codepoint | (face << 24);
        const int cx = (int)(pen + 0.5f);

        int bx0, by0, bw, bh;
        unsigned char *bitmap;

        GlyphCacheEntry *cached = find_glyph(key, sizeKey);
        if (cached) {
            bx0 = cached->bx0; by0 = cached->by0;
            bw = cached->bw; bh = cached->bh;
            bitmap = cached->bitmap;
        } else {
            int bx1, by1;
            stbtt_GetCodepointBitmapBox(f, codepoint, scale, scale, &bx0, &by0, &bx1, &by1);
            bw = bx1 - bx0;
            bh = by1 - by0;
            bitmap = NULL;
            if (bw > 0 && bh > 0) {
                bitmap = (unsigned char*)calloc((size_t)bw * (size_t)bh, 1);
                if (bitmap) {
                    stbtt_MakeCodepointBitmap(f, bitmap, bw, bh, bw, scale, scale, codepoint);
                    glyphCacheMisses++;
                    cache_glyph(key, sizeKey, bitmap, bw, bh, bx0, by0);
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
                    blend_px(buf->data + idx, r, g, b, alpha);
                }
            }
            // NÃO faz free(bitmap) aqui - ou já era dono do cache (hit),
            // ou acabou de ser entregue ao cache via cache_glyph (miss).
        }
        pen += advance_of(f, codepoint, peek(utext, i), size);
    }
}

int32_t canvas_measure_text(const char* text, float size) { return measure(text, size, 0); }
int32_t canvas_measure_text_bold(const char* text, float size) { return measure(text, size, 1); }
void canvas_draw_text(uint64_t handle, const char* text, int32_t x, int32_t y, float size,
                      int32_t r, int32_t g, int32_t b) {
    draw_text(handle, text, x, y, size, r, g, b, 0);
}
void canvas_draw_text_bold(uint64_t handle, const char* text, int32_t x, int32_t y, float size,
                           int32_t r, int32_t g, int32_t b) {
    draw_text(handle, text, x, y, size, r, g, b, 1);
}

// Imagem decodificada, sempre normalizada pra RGBA8888 de alpha reto; a conversao para o formato
// do canvas acontece em blend_px().
typedef struct {
    unsigned char *data; // RGBA8888, width*height*4 bytes
    int width;
    int height;
} ImageBuffer;

// Carrega um PNG do disco e decodifica pra RGBA8888 em memoria (stb_image, para a biblioteca nao
// depender de libpng). Retorna 0 em qualquer falha - arquivo inexistente, nao e PNG, corrompido ou
// sem memoria.
uint64_t canvas_load_image(const char* path) {
    if (!path) return 0;
    int width = 0, height = 0, channels = 0;
    unsigned char *pixels = stbi_load(path, &width, &height, &channels, 4);
    if (!pixels) return 0;
    ImageBuffer *img = (ImageBuffer*)malloc(sizeof(ImageBuffer));
    if (!img) { stbi_image_free(pixels); return 0; }
    img->data = pixels;
    img->width = width;
    img->height = height;
    return (uint64_t)(intptr_t)img;
}

void canvas_destroy_image(uint64_t handle) {
    ImageBuffer *img = (ImageBuffer*)(intptr_t)handle;
    if (img) {
        stbi_image_free(img->data);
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
            blend_px(buf->data + idx, sr, sg, sb, sa);
        }
    }

    if (useClip) {
        canvas_pop_clip(canvasHandle);
    }
}
