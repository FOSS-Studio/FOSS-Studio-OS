// StatusBar.hpp - ported from StatusBar.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class StatusBar : public View {
public:
    StatusBar() { setBackgroundColor(0xFF0F0F16); setSize(0,28); } // Paint.rgb(15,15,22)
    void setTime(const std::string& t) { time_ = t; }
    void setBattery(int32_t b) { battery_ = b < 0 ? 0 : (b > 100 ? 100 : b); }
    void setWifi(bool w) { wifi_ = w; }
    void setSignal(bool s) { signal_ = s; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        canvas.drawText(time_, absX+width()/2-(int32_t)(time_.size()*6.5f), absY+19, 12.0f, txR_,txG_,txB_);
        int32_t ix = absX+width()-8;
        std::string bat = std::to_string(battery_) + "%";
        canvas.drawText(bat, ix-(int32_t)(bat.size()*7.0f), absY+19, 12.0f, txR_,txG_,txB_);
        ix -= (int32_t)(bat.size()*7.0f)+4;
        if (wifi_)   { canvas.drawText("\xE2\x96\xB2", ix-16, absY+19, 12.0f, txR_,txG_,txB_); ix -= 20; }
        if (signal_) { canvas.drawText("\xE2\x96\x90", ix-14, absY+19, 12.0f, txR_,txG_,txB_); ix -= 18; }
    }
private:
    std::string time_ = "12:00";
    int32_t battery_ = 80;
    bool wifi_ = true, signal_ = true;
    uint8_t txR_=255,txG_=255,txB_=255;
};
}
