// ListView.hpp - ported from ListView.java.
#pragma once
#include <cstdint>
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
    void clearItems() { items_.clear(); selected_ = -1; }
    int32_t getSelected() const { return selected_; }
    std::string getSelectedItem() const { return (selected_>=0 && selected_<(int32_t)items_.size()) ? items_[selected_] : ""; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setItemHeight(int32_t h) { itemHeight_ = h; }

    // Titulo de secao acima do cartao e seta nas linhas que abrem outra tela.
    void setHeader(const std::string& h) { header_ = h; }
    void setShowChevron(bool c) { chevron_ = c; }
    int32_t headerHeight() const { return header_.empty() ? 0 : pt(32); }
    bool showsPress() const override { return true; }
    using ClickCallback = void(*)(void*);
    void setOnItemClickCallback(ClickCallback cb, void* ctx) { onItemClickFn_=cb; onItemClickCtx_=ctx; }

    void onClickAt(int32_t, int32_t localY) override {
        const int32_t idx = indexAt(localY);
        if (idx < 0) return;
        selected_ = idx;
        if (onItemClickFn_) onItemClickFn_(onItemClickCtx_);
    }
    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    // Lista agrupada do iOS: um cartao; o realce aparece so com o dedo em cima.
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t rh = row(), head = headerHeight(), m = pt(theme::kMargin), n = (int32_t)items_.size();
        const int32_t top = absY + head, cardH = std::min(height() - head, n * rh), radius = pt(theme::kRadius);
        if (head) textAt(canvas, header_, absX+m, absY, head, float(pt(13)), theme::kSecondary);
        if (cardH <= 0) return;
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, top, width(), cardH, radius, br,bg,bb,ba);
        ScopedClip clip(canvas, absX, top, width(), cardH);
        const int32_t press = pressedY_ < 0 ? -1 : indexAt(pressedY_);
        for (int32_t i = 0; i < n && i*rh < cardH; i++) {
            const int32_t iy = top + i*rh;
            if (i == press) {
                // o realce acompanha os cantos do cartao na primeira e na ultima linha
                ScopedClip line(canvas, absX, iy, width(), rh);
                fill(canvas, absX, i == 0 ? iy : iy - radius, width(),
                     rh + (i == 0 ? 0 : radius) + (i == n-1 ? 0 : radius), radius, theme::kPressed);
            }
            textAt(canvas, items_[i], absX+m, iy, rh, ts(), {txR_,txG_,txB_});
            if (chevron_) textAt(canvas, "\xE2\x80\xBA", absX+width()-m-pt(6), iy, rh, float(pt(22)), theme::kPlaceholder);
            if (i < n-1) canvas.fillRect(absX+m, iy+rh-1, width()-m, 1, 198,198,200,255);
        }
    }
private:
    int32_t indexAt(int32_t localY) const {
        const int32_t y = localY - headerHeight();
        if (y < 0) return -1;
        const int32_t i = y / row();
        return i < (int32_t)items_.size() ? i : -1;
    }
    std::string header_;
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
