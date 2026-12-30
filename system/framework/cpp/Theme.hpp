// Tema claro e escala em pontos (CTX/SPECS/componentes-ios.md). So as medidas INTERNAS dos componentes
// usam pt(); posicao, tamanho e *_set_text_size do app continuam em pixels (ADR-0006).
// A escala vale depois que a janela conecta: crie as Views depois de window_connect.
#pragma once

#include <cstdint>
#include <string>

#include "Canvas.hpp"

namespace rootos {

inline float g_uiScale = 1.0f;  // largura da tela / 390

inline int32_t pt(float v) { return static_cast<int32_t>(v * g_uiScale + 0.5f); }

// Tamanho de letra em pontos do iOS (corpo da letra): o renderer mede pela altura da linha da Inter.
inline float fpt(float v) { return v * 1.21f * g_uiScale; }

namespace theme {
struct Color { uint8_t r, g, b; };
inline constexpr Color kText{0, 0, 0}, kSecondary{110, 110, 115}, kPlaceholder{142, 142, 147},
    kSeparator{198, 198, 200}, kFill{229, 229, 234}, kPressed{209, 209, 214}, kSurface{255, 255, 255},
    kBlue{0, 122, 255}, kGreen{52, 199, 89}, kRed{255, 59, 48}, kWhite{255, 255, 255};
constexpr float kBody = 17, kSecondaryText = 15, kCaption = 11;  // pontos
constexpr float kRadius = 10, kCardRadius = 14, kRow = 44, kMargin = 16;
}  // namespace theme

// Texto na altura do meio de uma caixa que comeca em y e tem altura h.
inline void textAt(Canvas& c, const std::string& s, int32_t x, int32_t y, int32_t h, float size,
                   theme::Color k, bool bold = false) {
    const int32_t top = y + static_cast<int32_t>((h - size) / 2);
    if (bold) c.drawTextBold(s, x, top, size, k.r, k.g, k.b);
    else      c.drawText(s, x, top, size, k.r, k.g, k.b);
}

// Texto no centro da caixa.
inline void textCenter(Canvas& c, const std::string& s, int32_t x, int32_t y, int32_t w, int32_t h,
                       float size, theme::Color k, bool bold = false) {
    textAt(c, s, x + (w - Canvas::measureText(s, size, bold)) / 2, y, h, size, k, bold);
}

inline void fill(Canvas& c, int32_t x, int32_t y, int32_t w, int32_t h, int32_t radius, theme::Color k) {
    c.fillRoundRect(x, y, w, h, radius, k.r, k.g, k.b, 255);
}

}  // namespace rootos
