// TimePicker.hpp - ported from TimePicker.java. Up/down arrows drawn
// but not click-routed to hour/minute increment (onClickAt could add
// this later - original doesn't wire per-arrow clicks either).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class TimePicker : public View {
public:
    TimePicker() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(35,35,45)
    void setHour(int32_t h) { hour_ = h < 0 ? 0 : (h > (is24h_?23:12) ? (is24h_?23:12) : h); }
    void setMinute(int32_t m) { minute_ = m < 0 ? 0 : (m > 59 ? 59 : m); }
    int32_t getHour() const { return hour_; }
    int32_t getMinute() const { return minute_; }
    void set24h(bool b) { is24h_ = b; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 12, br,bg,bb,ba);
        char buf[24];
        snprintf(buf, sizeof(buf), "%02d:%02d%s", hour_, minute_, is24h_?"":(hour_<12?" AM":" PM"));
        std::string time(buf);
        const float ts = textSize_ > 0 ? textSize_ : float(pt(28));
        textCenter(canvas, time, absX, absY, width(), height(), ts, {txR_,txG_,txB_});
        textCenter(canvas, "\xE2\x96\xB2", absX, absY, width(), pt(28), float(pt(13)), theme::kBlue);
        textCenter(canvas, "\xE2\x96\xBC", absX, absY+height()-pt(28), width(), pt(28), float(pt(13)), theme::kBlue);
    }
private:
    int32_t hour_=12, minute_=0;
    bool is24h_ = true;
    uint8_t txR_=0,txG_=0,txB_=0;
    float textSize_ = 0.0f;
    uint8_t acR_=80,acG_=140,acB_=255;
};
}
