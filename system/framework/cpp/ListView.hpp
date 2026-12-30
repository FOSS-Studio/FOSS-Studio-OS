// ListView.hpp - ported from ListView.java.
#pragma once
#include <cstdint>
#include <algorithm>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class ListView : public View {
public:
    ListView() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(28,28,35)
    void addItem(const std::string& item) { items_.push_back(item); }
    void clearItems() { items_.clear(); values_.clear(); icons_.clear(); scrollY_ = 0; selected_ = -1; }
    int32_t getSelected() const { return selected_; }
    std::string getSelectedItem() const { return (selected_>=0 && selected_<(int32_t)items_.size()) ? items_[selected_] : ""; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setItemHeight(int32_t h) { itemHeight_ = h; }

    // Titulo de secao acima do cartao e seta nas linhas que abrem outra tela.
    void setHeader(const std::string& h) { header_ = h; }
    // Linha com um valor a direita, como em "Sobre".
    void addItemValue(const std::string& item, const std::string& v) {
        addItem(item);
        values_.resize(items_.size());
        values_.back() = v;
    }
    // Linha com icone: quadrado colorido arredondado com um simbolo branco.
    void addItemIcon(const std::string& item, const std::string& glyph, uint32_t rgb) {
        addItem(item);
        icons_.resize(items_.size());
        icons_.back() = {glyph, rgb};
    }
    void setShowChevron(bool c) { chevron_ = c; }
    int32_t headerHeight() const { return header_.empty() ? 0 : pt(32); }
    bool showsPress() const override { return true; }
    bool canScroll(bool vertical) const override { return vertical && maxScroll() > 0; }
    bool scrollBy(int32_t, int32_t dy) override {
        const int32_t before = scrollY_;
        scrollY_ = std::clamp(scrollY_ + dy, 0, maxScroll());
        return scrollY_ != before;
    }
    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        const int32_t idx = indexAt(localY);
        if (idx < 0) return;
        selected_ = idx;
        if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
    }
    float ts() const { return textSize_ > 0 ? textSize_ : (fpt(17)); }
    // Lista agrupada do iOS: um cartao; o realce aparece so com o dedo em cima.
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t rh = row(), head = headerHeight(), m = pt(theme::kMargin), n = (int32_t)items_.size();
        const int32_t top = absY + head, cardH = std::min(height() - head, n * rh - scrollY_), radius = pt(theme::kRadius);
        if (head) textAt(canvas, header_, absX+m, absY, head, (fpt(13)), theme::kSecondary);
        if (cardH <= 0) return;
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, top, width(), cardH, radius, br,bg,bb,ba);
        ScopedClip clip(canvas, absX, top, width(), cardH);
        const int32_t press = pressedY_ < 0 ? -1 : indexAt(pressedY_);
        for (int32_t i = scrollY_/rh; i < n && i*rh - scrollY_ < cardH; i++) {
            const int32_t iy = top + i*rh - scrollY_;
            if (i == press) {
                // o realce acompanha os cantos do cartao na primeira e na ultima linha
                ScopedClip line(canvas, absX, iy, width(), rh);
                fill(canvas, absX, i == 0 ? iy : iy - radius, width(),
                     rh + (i == 0 ? 0 : radius) + (i == n-1 ? 0 : radius), radius, theme::kPressed);
            }
            int32_t tx = absX+m;
            if (i < (int32_t)icons_.size() && !icons_[i].glyph.empty()) {
                const int32_t side = pt(29), top2 = iy + (rh-side)/2;
                const uint32_t c = icons_[i].rgb;
                canvas.fillRoundRect(tx, top2, side, side, pt(7), (c>>16)&255, (c>>8)&255, c&255, 255);
                textCenter(canvas, icons_[i].glyph, tx, top2, side, side, fpt(17), theme::kWhite);
                tx += side + pt(12);
            }
            textAt(canvas, items_[i], tx, iy, rh, ts(), {txR_,txG_,txB_});
            if (i < (int32_t)values_.size())
                textAt(canvas, values_[i], absX+width()-m-Canvas::measureText(values_[i], ts()), iy, rh, ts(), theme::kSecondary);
            if (chevron_) textAt(canvas, "\xE2\x80\xBA", absX+width()-m-pt(6), iy, rh, (fpt(22)), theme::kPlaceholder);
            if (i < n-1) canvas.fillRect(tx, iy+rh-1, absX+width()-tx, 1, 198,198,200,255);
        }
    }
private:
    int32_t maxScroll() const {
        return std::max(0, (int32_t)items_.size()*row() - (height() - headerHeight()));
    }
    int32_t scrollY_ = 0;
    int32_t indexAt(int32_t localY) const {
        if (localY < headerHeight()) return -1;
        const int32_t i = (localY - headerHeight() + scrollY_) / row();
        return i < (int32_t)items_.size() ? i : -1;
    }
    std::string header_;
    std::vector<std::string> values_;
    struct Icon { std::string glyph; uint32_t rgb = 0; };
    std::vector<Icon> icons_;
    bool chevron_ = false;
    std::vector<std::string> items_;
    int32_t selected_ = -1;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    int32_t itemHeight_ = 0;
    int32_t row() const { return itemHeight_ > 0 ? itemHeight_ : pt(theme::kRow); }
    ClickCallback onItemClickFn_=nullptr; void* onItemClickCtx_=nullptr;
};
}
