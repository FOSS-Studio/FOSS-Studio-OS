// TimePicker.hpp - ported from TimePicker.java. Up/down arrows drawn
// but not click-routed to hour/minute increment (onClickAt could add
// this later - original doesn't wire per-arrow clicks either).
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class TimePicker : public View {
public:
    TimePicker() { setBackgroundColor(0xFF23232D); } // Paint.rgb(35,35,45)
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
        int32_t tw = (int32_t)(time.size()*textSize_*0.55f);
        canvas.drawText(time, absX+width()/2-tw/2, absY+(int32_t)(height()/2.0f+textSize_/3.0f), textSize_, txR_,txG_,txB_);
        canvas.drawText("\xE2\x96\xB2", absX+width()/2-tw/2-2, absY+20, 14.0f, acR_,acG_,acB_);
        canvas.drawText("\xE2\x96\xBC", absX+width()/2-tw/2-2, absY+height()-6, 14.0f, acR_,acG_,acB_);
    }
private:
    int32_t hour_=12, minute_=0;
    bool is24h_ = true;
    uint8_t txR_=220,txG_=220,txB_=220;
    float textSize_ = 28.0f;
    uint8_t acR_=80,acG_=140,acB_=255;
};
}
