// ImageView.hpp - ported from ImageView.java. src_ is decoded into a
// real rootos::Image ONCE (cached on the instance, invalidated only
// when setSrc() changes the path) - draw() never redecodes per frame,
// same "decode once, blit many" philosophy as everywhere else this
// pass. Falls back to the old filename-as-text placeholder if src_
// fails to load (missing file, corrupt PNG) instead of going blank.
#pragma once
#include <cstdint>
#include <string>
#include <memory>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class ImageView : public View {
public:
    ImageView() = default;
    void setSrc(const std::string& s) {
        src_ = s;
        image_.reset();
        imageLoadAttempted_ = false;
    }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint32_t bg = getBackgroundColor();
        uint8_t r,g,b,a;
        if ((bg >> 24 & 0xFF) > 0) unpackARGB(bg, r,g,b,a);
        else { r=60;g=60;b=70;a=255; }
        canvas.fillRect(absX, absY, width(), height(), r,g,b,a);

        if (!src_.empty()) {
            if (!imageLoadAttempted_) {
                image_ = std::make_unique<Image>(src_);
                imageLoadAttempted_ = true;
            }
            if (image_ && image_->isValid()) {
                canvas.drawImage(*image_, absX, absY, width(), height(), ImageScaleMode::Fill);
            } else {
                canvas.drawText(src_, absX+4, absY+height()/2, 11.0f, 180,180,180);
            }
        }
    }
private:
    std::string src_;
    std::unique_ptr<Image> image_;
    bool imageLoadAttempted_ = false;
};
}
