// DatePicker.hpp - ported from DatePicker.java. Simplified: draws a
// fixed 28-day grid (matches the original, which also hardcodes
// d<=28 regardless of actual month length - not fixed here, ported
// as-is). onClickAt selects the day under the tap.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class DatePicker : public View {
public:
    DatePicker() { setBackgroundColor(0xFF23232D); } // Paint.rgb(35,35,45)
    void setDay(int32_t d) { day_ = d<1?1:(d>31?31:d); }
    void setMonth(int32_t m) { month_ = m<1?1:(m>12?12:m); }
    void setYear(int32_t y) { year_ = y; }
    int32_t getDay() const { return day_; }
    int32_t getMonth() const { return month_; }
    int32_t getYear() const { return year_; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    void onClickAt(int32_t localX, int32_t localY) override {
        if (localY < 70) return; // header/weekday row, not a day cell
        int32_t cw = width() / 7;
        int32_t col = localX / cw;
        int32_t row = (localY - 70) / 24;
        int32_t d = row*7 + col + 1;
        if (d >= 1 && d <= 28) { setDay(d); if (onChangedFn_) onChangedFn_(onChangedCtx_); }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        static const char* MONTHS[] = {"Jan","Fev","Mar","Abr","Mai","Jun","Jul","Ago","Set","Out","Nov","Dez"};
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), 12, br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), 40, 12, hR_,hG_,hB_,255);
        std::string header = std::string(MONTHS[month_-1]) + " " + std::to_string(year_);
        canvas.drawText(header, absX+width()/2-(int32_t)(header.size()*8.0f), absY+26, 15.0f, 255,255,255);
        canvas.drawText("\xE2\x97\x80", absX+8, absY+26, 15.0f, 255,255,255);
        canvas.drawText("\xE2\x96\xB6", absX+width()-22, absY+26, 15.0f, 255,255,255);
        static const char* DAYS[] = {"D","S","T","Q","Q","S","S"};
        int32_t cw = width()/7;
        for (int32_t i=0;i<7;i++) canvas.drawText(DAYS[i], absX+i*cw+cw/2-5, absY+58, 12.0f, 150,150,170);
        for (int32_t d=1; d<=28; d++) {
            int32_t col=(d-1)%7, row=(d-1)/7;
            int32_t dx = absX+col*cw+cw/2-7, dy = absY+70+row*24;
            if (d == day_) {
                canvas.fillCircle(dx+7, dy-5, 12, acR_,acG_,acB_,255);
                canvas.drawText(std::to_string(d), dx, dy, 13.0f, 255,255,255);
            } else {
                canvas.drawText(std::to_string(d), dx, dy, 13.0f, txR_,txG_,txB_);
            }
        }
    }
private:
    int32_t day_=1, month_=1, year_=2025;
    uint8_t txR_=220,txG_=220,txB_=220;
    uint8_t hR_=40,hG_=80,hB_=140;
    uint8_t acR_=80,acG_=140,acB_=255;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
