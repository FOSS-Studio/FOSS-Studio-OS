// AutoCompleteTextView.hpp - ported from AutoCompleteTextView.java.
// Suggestion dropdown NOT rendered - needs a popup/overlay system
// that doesn't exist yet. setSuggestions() stores the list for future
// use once that exists; only the text field itself draws.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class AutoCompleteTextView : public View {
public:
    AutoCompleteTextView() { setBackgroundColor(0xFF232328); } // Paint.rgb(35,35,40)
    void setText(const std::string& t) { text_ = t; }
    const std::string& getText() const { return text_; }
    void setHint(const std::string& h) { hint_ = h; }
    void setSuggestions(const std::vector<std::string>& s) { suggestions_ = s; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 8, br,bg,bb,ba);
        canvas.strokeRoundRect(absX, absY, width(), height(), 8, 1, 80,80,100,255);
        const std::string& disp = text_.empty() ? hint_ : text_;
        uint8_t r = text_.empty()?120:220, g = text_.empty()?120:220, b = text_.empty()?120:220;
        canvas.drawText(disp, absX+10, absY+(int32_t)(height()/2.0f+textSize_/3.0f), textSize_, r,g,b);
        canvas.drawText("\xE2\x96\xBC", absX+width()-20, absY+(int32_t)(height()/2.0f+5.0f), 14.0f, 150,150,150);
    }
private:
    std::string text_, hint_;
    std::vector<std::string> suggestions_;
    float textSize_ = 15.0f;
};
}
