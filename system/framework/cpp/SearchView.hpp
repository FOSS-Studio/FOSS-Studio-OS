// SearchView.hpp - ported from SearchView.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class SearchView : public View {
public:
    SearchView() { setBackgroundColor(0xFFE5E5EA); } // Paint.rgb(40,40,50)
    void setQuery(const std::string& q) { query_ = q; }
    const std::string& getQuery() const { return query_; }
    void setHint(const std::string& h) { hint_ = h; }

    using SearchCallback = void(*)(void*);
    void setOnSearchCallback(SearchCallback cb, void* ctx) { onSearchFn_=cb; onSearchCtx_=ctx; }
    void onClick() override { if (onSearchFn_) onSearchFn_(onSearchCtx_); View::onClick(); }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t h = height();
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), h, pt(theme::kRadius), br,bg,bb,ba);
        const int32_t lx = absX+pt(16), ly = absY+h/2-pt(1);
        canvas.strokeCircle(lx, ly, pt(6), pt(2), 142,142,147,255);
        for (int32_t i = pt(5); i <= pt(9); i++) canvas.fillCircle(lx+i, ly+i, pt(1), 142,142,147,255);
        textAt(canvas, query_.empty() ? hint_ : query_, absX+pt(32), absY, h, ts(), query_.empty() ? theme::kPlaceholder : theme::kText);
    }
private:
    std::string query_, hint_ = "Pesquisar...";
    float textSize_ = 0.0f;  // 0: tamanho do tema
    SearchCallback onSearchFn_=nullptr; void* onSearchCtx_=nullptr;
};
}
