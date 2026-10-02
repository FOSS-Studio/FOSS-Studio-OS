// SearchView.hpp - ported from SearchView.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class SearchView : public View {
public:
    SearchView() { setBackgroundColor(0xFF282832); } // Paint.rgb(40,40,50)
    void setQuery(const std::string& q) { query_ = q; }
    const std::string& getQuery() const { return query_; }
    void setHint(const std::string& h) { hint_ = h; }

    using SearchCallback = void(*)(void*);
    void setOnSearchCallback(SearchCallback cb, void* ctx) { onSearchFn_=cb; onSearchCtx_=ctx; }
    void onClick() override { if (onSearchFn_) onSearchFn_(onSearchCtx_); View::onClick(); }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        int32_t h = height();
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), h, h/2, br,bg,bb,ba);
        canvas.drawText("\xE2\x8C\x95", absX+10, absY+(int32_t)(h/2.0f+h*0.2f), h*0.55f, 150,150,150);
        const std::string& disp = query_.empty() ? hint_ : query_;
        uint8_t r = query_.empty()?120:220, g = query_.empty()?120:220, b = query_.empty()?120:220;
        canvas.drawText(disp, absX+h+4, absY+(int32_t)(h/2.0f+textSize_/3.0f), textSize_, r,g,b);
    }
private:
    std::string query_, hint_ = "Pesquisar...";
    float textSize_ = 15.0f;
    SearchCallback onSearchFn_=nullptr; void* onSearchCtx_=nullptr;
};
}
