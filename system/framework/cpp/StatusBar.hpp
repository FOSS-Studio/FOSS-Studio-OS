// StatusBar.hpp - ported from StatusBar.java.
#pragma once
#include <cstdint>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class StatusBar : public View {
public:
    StatusBar() { setBackgroundColor(0xFFF9F9F9); setSize(0,pt(28)); } // Paint.rgb(15,15,22)
    void setTime(const std::string& t) { time_ = t; }
    void setBattery(int32_t b) { battery_ = b < 0 ? 0 : (b > 100 ? 100 : b); }
    void setWifi(bool w) { wifi_ = w; }
    void setSignal(bool s) { signal_ = s; }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        View::draw(canvas, absX, absY);
        const float s = float(pt(13));
        const theme::Color k{txR_,txG_,txB_};
        textCenter(canvas, time_, absX, absY, width(), height(), s, k);
        int32_t x = absX+width()-pt(8);
        auto put = [&](const std::string& t) {
            x -= Canvas::measureText(t, s);
            textAt(canvas, t, x, absY, height(), s, k);
            x -= pt(5);
        };
        put(std::to_string(battery_) + "%");
        if (wifi_) put("\xE2\x96\xB2");
        if (signal_) put("\xE2\x96\x90");
    }
private:
    std::string time_ = "12:00";
    int32_t battery_ = 80;
    bool wifi_ = true, signal_ = true;
    uint8_t txR_=0,txG_=0,txB_=0;
};
}
