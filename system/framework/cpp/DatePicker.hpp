// DatePicker.hpp - ported from DatePicker.java. Simplified: draws a
// fixed 28-day grid (matches the original, which also hardcodes
// d<=28 regardless of actual month length - not fixed here, ported
// as-is). onClickAt selects the day under the tap.
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class DatePicker : public View {
public:
    DatePicker() { setBackgroundColor(0xFFFFFFFF); } // Paint.rgb(35,35,45)
    void setDay(int32_t d) { day_ = d<1?1:(d>31?31:d); }
    void setMonth(int32_t m) { month_ = m<1?1:(m>12?12:m); }
    void setYear(int32_t y) { year_ = y; }
    int32_t getDay() const { return day_; }
    int32_t getMonth() const { return month_; }
    int32_t getYear() const { return year_; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    // Cabecalho (2 linhas) e 4 semanas: encolhe para caber na altura que o app deu.
    int32_t row() const { return std::min(pt(32), height() / 6); }
    void onClickAt(int32_t localX, int32_t localY) override {
        const int32_t rh = row(), head = 2*rh;
        if (rh <= 0 || localY < head) return;  // cabecalho e dias da semana
        const int32_t cw = width() / 7;
        if (cw <= 0) return;
        const int32_t d = (localY - head) / rh * 7 + localX / cw + 1;
        if (d >= 1 && d <= 28) { setDay(d); if (onChangedFn_) onChangedFn_(onChangedCtx_); }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        static const char* MONTHS[] = {"Jan","Fev","Mar","Abr","Mai","Jun","Jul","Ago","Set","Out","Nov","Dez"};
        static const char* DAYS[] = {"D","S","T","Q","Q","S","S"};
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kCardRadius), br,bg,bb,ba);
        const int32_t cw = width()/7, rh = row(), head = 2*rh, title = rh*5/4, side = pt(40);
        const float body = std::min((fpt(17)), rh*0.65f);
        const std::string header = std::string(MONTHS[month_-1]) + " " + std::to_string(year_);
        textCenter(canvas, header, absX, absY, width(), title, body, theme::kText, true);
        textCenter(canvas, "\xE2\x80\xB9", absX, absY, side, title, title*0.8f, theme::kBlue);
        textCenter(canvas, "\xE2\x80\xBA", absX+width()-side, absY, side, title, title*0.8f, theme::kBlue);
        for (int32_t i=0;i<7;i++) textCenter(canvas, DAYS[i], absX+i*cw, absY+title, cw, head-title, body*0.75f, theme::kPlaceholder);
        for (int32_t d=1; d<=28; d++) {
            const int32_t x = absX+(d-1)%7*cw, y = absY+head+(d-1)/7*rh;
            if (d == day_) canvas.fillCircle(x+cw/2, y+rh/2, rh/2, acR_,acG_,acB_,255);
            textCenter(canvas, std::to_string(d), x, y, cw, rh, body, d == day_ ? theme::kWhite : theme::Color{txR_,txG_,txB_});
        }
    }
private:
    int32_t day_=1, month_=1, year_=2025;
    uint8_t txR_=0,txG_=0,txB_=0;
        uint8_t acR_=0,acG_=122,acB_=255;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
