// AutoCompleteTextView.hpp - ported from AutoCompleteTextView.java.
// Suggestion dropdown NOT rendered - needs a popup/overlay system
// that doesn't exist yet. setSuggestions() stores the list for future
// use once that exists; only the text field itself draws.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "TextInput.hpp"
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class AutoCompleteTextView : public TextInput {
public:
    AutoCompleteTextView() { setBackgroundColor(0xFFE5E5EA); } // Paint.rgb(35,35,40)
    void setText(const std::string& t) { text_ = t; }
    const std::string& getText() const { return text_; }
    void setHint(const std::string& h) { hint_ = h; }
    void setSuggestions(const std::vector<std::string>& s) { suggestions_ = s; }
    float ts() const { return textSize_ > 0 ? textSize_ : (fpt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kRadius), br,bg,bb,ba);
        drawField(canvas, absX+pt(10), absY, width()-pt(40), text_, hint_, ts(), theme::kText, theme::kPlaceholder);
        textAt(canvas, "\xE2\x96\xBC", absX+width()-pt(24), absY, height(), (fpt(13)), theme::kPlaceholder);
    }
protected:
    std::string& value() override { return text_; }
private:
    std::string text_, hint_;
    std::vector<std::string> suggestions_;
    float textSize_ = 0.0f;  // 0: tamanho do tema
};
}
