// Canvas.hpp
//
// Thin C++ wrapper over the pure C functions in render.c
// (canvas_create, canvas_draw_rect, canvas_draw_text, etc). This is
// what View::draw(Canvas& canvas) receives - View subclasses call
// canvas.fillRect(...)/canvas.drawText(...) instead of calling the C
// functions directly, so the View layer stays free of raw handle
// management.
//
// fillRoundRect()/strokeRoundRect() added once CheckBox needed rounded
// corners with a border - render.c gained canvas_draw_round_rect()/
// canvas_draw_round_rect_stroke() for this (see render.c's own notes -
// this capability never existed before, not even in the old JNI
// version).
//
// NOT YET TESTED end-to-end with real font loading - canvas_load_font
// requires a real .ttf file on disk, which this pass doesn't have
// access to verify against. The rect-drawing path IS tested (see
// render.c's own validation).

#pragma once

#include <cstdint>
#include <string>

// Declarations from render.c - no header existed for it before this
// pass since it was only ever called via JNI exports. These match
// the actual function signatures in render.c exactly.
extern "C" {
    uint64_t canvas_create(int32_t width, int32_t height);
    void canvas_destroy(uint64_t handle);
    unsigned char* canvas_get_pixels(uint64_t handle, int32_t* outSize);
    int32_t canvas_width(uint64_t handle);
    int32_t canvas_height(uint64_t handle);
    int32_t canvas_load_font(const char* path);
    void canvas_draw_rect(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                           int32_t r, int32_t g, int32_t b, int32_t a);
    void canvas_draw_round_rect(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                                 int32_t radius, int32_t r, int32_t g, int32_t b, int32_t a);
    void canvas_draw_round_rect_stroke(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h,
                                        int32_t radius, int32_t strokeWidth,
                                        int32_t r, int32_t g, int32_t b, int32_t a);
    void canvas_draw_circle(uint64_t handle, int32_t cx, int32_t cy, int32_t radius,
                             int32_t r, int32_t g, int32_t b, int32_t a);
    void canvas_draw_circle_stroke(uint64_t handle, int32_t cx, int32_t cy, int32_t radius,
                                    int32_t strokeWidth, int32_t r, int32_t g, int32_t b, int32_t a);
    void canvas_draw_text(uint64_t handle, const char* text,
                           int32_t x, int32_t y, float size,
                           int32_t r, int32_t g, int32_t b);
    int32_t canvas_measure_text(const char* text, float size);
    int32_t canvas_measure_text_bold(const char* text, float size);
    int32_t canvas_load_face(int32_t slot, const char* path);
    void canvas_draw_text_bold(uint64_t handle, const char* text, int32_t x, int32_t y, float size,
                               int32_t r, int32_t g, int32_t b);
    void canvas_push_clip(uint64_t handle, int32_t x, int32_t y, int32_t w, int32_t h);
    void canvas_pop_clip(uint64_t handle);

    uint64_t canvas_load_image(const char* path);
    void canvas_destroy_image(uint64_t handle);
    int32_t canvas_image_width(uint64_t handle);
    int32_t canvas_image_height(uint64_t handle);
    void canvas_draw_image(uint64_t canvasHandle, uint64_t imageHandle,
                            int32_t x, int32_t y, int32_t w, int32_t h,
                            int32_t scaleMode);
}

namespace rootos {

// 0 = stretch (ignora aspect ratio), 1 = fit (cabe inteira, letterbox),
// 2 = fill (cobre tudo, corta o excesso) - espelha exatamente os modos
// de canvas_draw_image em render.c.
enum class ImageScaleMode : int32_t {
    Stretch = 0,
    Fit = 1,
    Fill = 2,
};

// RAII sobre canvas_load_image/canvas_destroy_image. Decodifica o PNG
// UMA VEZ no construtor - Canvas::drawImage() só faz blit em cima do
// que já está decodificado aqui, nunca reabre o arquivo.
//
// Falha de carregamento (arquivo inexistente, PNG corrompido) não
// lança exceção - deixa handle_ == 0 e isValid() == false, pra
// combinar com o resto do código deste framework (que também não usa
// exceções em lugar nenhum). Sempre confira isValid() antes de usar.
class Image {
public:
    explicit Image(const std::string& path) {
        handle_ = canvas_load_image(path.c_str());
    }

    ~Image() {
        if (handle_ != 0) {
            canvas_destroy_image(handle_);
        }
    }

    // Não-copiável (dono de um handle único) - mesma política do Canvas.
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;

    // Movível - transfere a posse do handle, deixa a origem vazia.
    Image(Image&& other) noexcept : handle_(other.handle_) {
        other.handle_ = 0;
    }
    Image& operator=(Image&& other) noexcept {
        if (this != &other) {
            if (handle_ != 0) canvas_destroy_image(handle_);
            handle_ = other.handle_;
            other.handle_ = 0;
        }
        return *this;
    }

    bool isValid() const { return handle_ != 0; }
    int32_t width() const { return canvas_image_width(handle_); }
    int32_t height() const { return canvas_image_height(handle_); }
    uint64_t handle() const { return handle_; }

private:
    uint64_t handle_ = 0;
};

class Canvas {
public:
    Canvas(int32_t width, int32_t height) {
        handle_ = canvas_create(width, height);
    }

    ~Canvas() {
        if (handle_ != 0) {
            canvas_destroy(handle_);
        }
    }

    // Non-copyable - owns a unique render buffer handle.
    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    int32_t width() const { return canvas_width(handle_); }
    int32_t height() const { return canvas_height(handle_); }

    void fillRect(int32_t x, int32_t y, int32_t w, int32_t h,
                  uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        canvas_draw_rect(handle_, x, y, w, h, r, g, b, a);
    }

    // radius <= 0 degenerates to a plain rect (no corner cutout).
    void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius,
                        uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        canvas_draw_round_rect(handle_, x, y, w, h, radius, r, g, b, a);
    }

    // Outline only - paints a border strokeWidth pixels thick, leaves
    // the interior untouched (see render.c's canvas_draw_round_rect_stroke
    // for exactly how the "hole" is computed).
    void strokeRoundRect(int32_t x, int32_t y, int32_t w, int32_t h,
                          int32_t radius, int32_t strokeWidth,
                          uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        canvas_draw_round_rect_stroke(handle_, x, y, w, h, radius, strokeWidth, r, g, b, a);
    }

    void fillCircle(int32_t cx, int32_t cy, int32_t radius,
                     uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        canvas_draw_circle(handle_, cx, cy, radius, r, g, b, a);
    }

    void strokeCircle(int32_t cx, int32_t cy, int32_t radius, int32_t strokeWidth,
                       uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
        canvas_draw_circle_stroke(handle_, cx, cy, radius, strokeWidth, r, g, b, a);
    }

    void drawText(const std::string& text, int32_t x, int32_t y, float size,
                  uint8_t r, uint8_t g, uint8_t b) {
        canvas_draw_text(handle_, text.c_str(), x, y, size, r, g, b);
    }

    static int32_t measureText(const std::string& text, float size, bool bold = false) {
        return bold ? canvas_measure_text_bold(text.c_str(), size) : canvas_measure_text(text.c_str(), size);
    }
    void drawTextBold(const std::string& text, int32_t x, int32_t y, float size,
                      uint8_t r, uint8_t g, uint8_t b) {
        canvas_draw_text_bold(handle_, text.c_str(), x, y, size, r, g, b);
    }
    static bool loadFace(int32_t slot, const std::string& path) {
        return canvas_load_face(slot, path.c_str()) != 0;
    }

    static bool loadFont(const std::string& path) {
        return canvas_load_font(path.c_str()) != 0;
    }

    // Recorta os desenhos seguintes à caixa (x,y,w,h), intersectado com
    // qualquer clip já ativo (ver canvas_push_clip em render.c - a
    // pilha suporta até 32 níveis aninhados). TODO push precisa do seu
    // pop correspondente - prefira ScopedClip abaixo em vez de chamar
    // isso diretamente, pra não vazar um clip aberto se o código no
    // meio fizer return cedo/lançar.
    void pushClip(int32_t x, int32_t y, int32_t w, int32_t h) {
        canvas_push_clip(handle_, x, y, w, h);
    }

    void popClip() {
        canvas_pop_clip(handle_);
    }

    // Desenha img na caixa (x,y,w,h) com o modo de escala pedido. img
    // precisa ter isValid()==true - checar isso é responsabilidade de
    // quem chama (mesma política do resto do arquivo: sem exceções).
    void drawImage(const Image& img, int32_t x, int32_t y, int32_t w, int32_t h,
                   ImageScaleMode scaleMode = ImageScaleMode::Stretch) {
        canvas_draw_image(handle_, img.handle(), x, y, w, h, static_cast<int32_t>(scaleMode));
    }

    // Acesso direto ao buffer: BGRA pre-multiplicado, width * 4 bytes por linha (o formato do DDS).
    // outSize recebe o tamanho em bytes.
    unsigned char* rawPixels(int32_t* outSize) {
        return canvas_get_pixels(handle_, outSize);
    }

    uint64_t handle() const { return handle_; }

private:
    uint64_t handle_ = 0;
};

// RAII pra canvas.pushClip()/popClip() - dá push no construtor, pop
// garantido no destrutor (mesmo em caminho de erro/return antecipado).
// Uso: { ScopedClip clip(canvas, x, y, w, h); ... desenha ... } - o
// pop acontece sozinho quando `clip` sai de escopo. Existe
// principalmente porque ScrollView/HorizontalScrollView (e agora o
// modo "fill" de drawImage) empilham e desempilham clip em quase todo
// draw() - fácil esquecer o pop manual numa dessas.
class ScopedClip {
public:
    ScopedClip(Canvas& canvas, int32_t x, int32_t y, int32_t w, int32_t h)
        : canvas_(canvas) {
        canvas_.pushClip(x, y, w, h);
    }
    ~ScopedClip() {
        canvas_.popClip();
    }

    ScopedClip(const ScopedClip&) = delete;
    ScopedClip& operator=(const ScopedClip&) = delete;

private:
    Canvas& canvas_;
};

} // namespace rootos
