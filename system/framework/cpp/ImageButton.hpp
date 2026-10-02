// ImageButton.hpp - ported from ImageButton.java. Loads src_ into a
// real decoded rootos::Image (via Canvas::drawImage) once per src_
// change, cached on the instance - never redecodes per frame. Falls
// back to the old glyph placeholder if src_ is empty or fails to load
// (missing file, corrupt PNG) so a bad path never leaves the button
// visually blank with no clue why.
#pragma once
#include <cstdint>
#include <string>
#include <memory>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ImageButton : public View {
public:
    ImageButton() { setBackgroundColor(0xFF32323F); } // Paint.rgb(50,50,65)... wait, actually rgb(50,50,65)=0x32323F approx
    void setSrc(const std::string& s) {
        src_ = s;
        image_.reset();          // invalida o decode em cache
        imageLoadAttempted_ = false; // recarrega (lazy) no próximo draw()
    }
    void setBorderColor(uint8_t r,uint8_t g,uint8_t b) { bR_=r;bG_=g;bB_=b; }

    using ClickCallback = void(*)(void*);
    void setOnClickCb(ClickCallback cb, void* ctx) { clickFn_=cb; clickCtx_=ctx; }
    void onClick() override { if (clickFn_) clickFn_(clickCtx_); View::onClick(); }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 10, br,bg,bb,ba);
        canvas.strokeRoundRect(absX, absY, width(), height(), 10, 1, bR_,bG_,bB_,255);

        if (!src_.empty() && !imageLoadAttempted_) {
            image_ = std::make_unique<Image>(src_);
            imageLoadAttempted_ = true;
        }

        if (image_ && image_->isValid()) {
            // ScopedClip mantém a imagem dentro da caixa retangular do
            // botão (importante no modo Fill, que pode escalar além dos
            // limites antes de cortar). NÃO recorta pros cantos
            // arredondados em si - render.c só tem clip retangular, então
            // os 4 cantos da imagem ainda ficam quadrados por baixo da
            // borda arredondada. Aceitável por ora; clip com cantos
            // arredondados exigiria um recurso novo em render.c.
            ScopedClip clip(canvas, absX, absY, width(), height());
            canvas.drawImage(*image_, absX, absY, width(), height(), ImageScaleMode::Fill);
        } else {
            std::string glyph = src_.empty() ? std::string("\xF0\x9F\x96\xBC") : src_.substr(0,1);
            float iconSize = (width() < height() ? width() : height()) * 0.5f;
            canvas.drawText(glyph, absX+width()/2-8, absY+(int32_t)(height()/2.0f+iconSize/3.0f), iconSize, 160,160,180);
        }
    }
private:
    std::string src_;
    std::unique_ptr<Image> image_;
    bool imageLoadAttempted_ = false;
    uint8_t bR_=80,bG_=80,bB_=100;
    ClickCallback clickFn_=nullptr; void* clickCtx_=nullptr;
};
}
