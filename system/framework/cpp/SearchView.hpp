// SearchView.hpp - ported from SearchView.java.
#pragma once
#include <cstdint>
#include <string>
#include "TextInput.hpp"
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class SearchView : public TextInput {
public:
    SearchView() { setBackgroundColor(0xFFE5E5EA); } // Paint.rgb(40,40,50)
    void setQuery(const std::string& q) { query_ = q; }
    const std::string& getQuery() const { return query_; }
    void setHint(const std::string& h) { hint_ = h; }

    using SearchCallback = void(*)(void*);
    // Busca quando o teclado confirma (Enter).
    void setOnSearchCallback(SearchCallback cb, void* ctx) { setOnSubmitCallback(cb, ctx); }

    float ts() const { return textSize_ > 0 ? textSize_ : (fpt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t h = height();
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), h, pt(theme::kRadius), br,bg,bb,ba);
        const int32_t lx = absX+pt(16), ly = absY+h/2-pt(1);
        canvas.strokeCircle(lx, ly, pt(6), pt(2), 142,142,147,255);
        for (int32_t i = pt(5); i <= pt(9); i++) canvas.fillCircle(lx+i, ly+i, pt(1), 142,142,147,255);
        drawField(canvas, absX+pt(32), absY, width()-pt(40), query_, hint_, ts(), theme::kText, theme::kPlaceholder);
    }
protected:
    std::string& value() override { return query_; }
private:
    std::string query_, hint_ = "Pesquisar...";
    float textSize_ = 0.0f;  // 0: tamanho do tema
};
}
