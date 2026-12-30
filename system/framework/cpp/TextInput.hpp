// Base dos campos de texto: foco, edicao em UTF-8 e cursor. Quem fala com o teclado e a Window.
#pragma once

#include <cstdint>
#include <string>

#include "Theme.hpp"
#include "View.hpp"

namespace rootos {

class TextInput : public View {
public:
    using Callback = void (*)(void*);
    void setOnChangeCallback(Callback cb, void* ctx) { changeFn_ = cb; changeCtx_ = ctx; }
    void setOnSubmitCallback(Callback cb, void* ctx) { submitFn_ = cb; submitCtx_ = ctx; }

    bool acceptsText() const override { return true; }
    // codepoint do teclado; 8 apaga e 10 confirma (dds/msg.h).
    void typeText(uint32_t cp) override {
        std::string& s = value();
        if (cp == 10) {
            if (submitFn_) submitFn_(submitCtx_);
            return;
        }
        if (cp == 8) {
            if (s.empty()) return;
            while (s.size() > 1 && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
            s.pop_back();
        } else if (cp < 32 || cp > 0x10FFFF) {
            return;
        } else if (cp < 0x80) {
            s += char(cp);
        } else if (cp < 0x800) {
            s += char(0xC0 | (cp >> 6));
            s += char(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += char(0xE0 | (cp >> 12));
            s += char(0x80 | ((cp >> 6) & 0x3F));
            s += char(0x80 | (cp & 0x3F));
        } else {
            s += char(0xF0 | (cp >> 18));
            s += char(0x80 | ((cp >> 12) & 0x3F));
            s += char(0x80 | ((cp >> 6) & 0x3F));
            s += char(0x80 | (cp & 0x3F));
        }
        if (changeFn_) changeFn_(changeCtx_);
    }

protected:
    virtual std::string& value() = 0;

    // Texto (ou a dica) com cursor, recortado; o que nao cabe some pela esquerda enquanto se digita.
    void drawField(Canvas& canvas, int32_t x, int32_t y, int32_t w, const std::string& shown,
                   const std::string& hint, float size, theme::Color color, theme::Color hintColor) {
        const int32_t tw = Canvas::measureText(shown, size), room = w - pt(3);
        const int32_t shift = isFocused() && tw > room ? tw - room : 0;
        ScopedClip clip(canvas, x, y, w, height());
        textAt(canvas, shown.empty() ? hint : shown, x - shift, y, height(), size, shown.empty() ? hintColor : color);
        if (isFocused())
            canvas.fillRect(x - shift + tw, y + pt(8), pt(2), height() - pt(16), 0,122,255,255);
    }

private:
    Callback changeFn_ = nullptr, submitFn_ = nullptr;
    void* changeCtx_ = nullptr;
    void* submitCtx_ = nullptr;
};

}  // namespace rootos
