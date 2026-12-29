// TextClock.hpp - ported from TextClock.java. Uses real wall-clock
// time via <ctime> (the original used java.util.Calendar - same
// intent, real current time, just the C++ standard equivalent).
// `format` field is stored but, same as the original, never actually
// applied (original hardcodes "%02d:%02d:%02d" regardless of the
// format string) - ported faithfully, not "fixed".
#pragma once
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class TextClock : public View {
public:
    TextClock() = default;
    void setFormat(const std::string& f) { format_ = f; } // stored, not applied - matches source
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setTextSize(float s) { textSize_ = s; }
    void setShowDate(bool s) { showDate_ = s; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        time_t t = time(nullptr);
        struct tm lt; localtime_r(&t, &lt);
        char buf[16];
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d", lt.tm_hour, lt.tm_min, lt.tm_sec);
        const float ts = textSize_ > 0 ? textSize_ : float(pt(28));
        canvas.drawText(buf, absX, absY, ts, txR_,txG_,txB_);
        if (showDate_) {
            char dbuf[24];
            snprintf(dbuf, sizeof(dbuf), "%02d/%02d/%04d", lt.tm_mday, lt.tm_mon+1, lt.tm_year+1900);
            canvas.drawText(dbuf, absX, absY+(int32_t)(ts*1.15f), ts*0.6f, 110,110,115);
        }
    }
private:
    std::string format_ = "HH:mm:ss";
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 0.0f;
    bool showDate_ = false;
};
}
