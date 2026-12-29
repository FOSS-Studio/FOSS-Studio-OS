// AutoCompleteTextView.hpp - ported from AutoCompleteTextView.java.
// Suggestion dropdown NOT rendered - needs a popup/overlay system
// that doesn't exist yet. setSuggestions() stores the list for future
// use once that exists; only the text field itself draws.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class AutoCompleteTextView : public View {
public:
    AutoCompleteTextView() { setBackgroundColor(0xFFE5E5EA); } // Paint.rgb(35,35,40)
    void setText(const std::string& t) { text_ = t; }
    const std::string& getText() const { return text_; }
    void setHint(const std::string& h) { hint_ = h; }
    void setSuggestions(const std::vector<std::string>& s) { suggestions_ = s; }
    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kRadius), br,bg,bb,ba);
        textAt(canvas, text_.empty() ? hint_ : text_, absX+pt(10), absY, height(), ts(), text_.empty() ? theme::kPlaceholder : theme::kText);
        textAt(canvas, "\xE2\x96\xBC", absX+width()-pt(24), absY, height(), float(pt(13)), theme::kPlaceholder);
    }
private:
    std::string text_, hint_;
    std::vector<std::string> suggestions_;
    float textSize_ = 0.0f;  // 0: tamanho do tema
};
}
