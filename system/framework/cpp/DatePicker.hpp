// DatePicker.hpp - calendario de um mes, com os dias certos e o dia da semana; as setas trocam de mes.
// O dia guardado vale de 1 a 31; getDay() devolve no maximo o ultimo dia do mes, assim o app pode
// definir dia, mes e ano em qualquer ordem.
#pragma once
#include <algorithm>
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
    void setYear(int32_t y) { year_ = y<1?1:(y>9999?9999:y); }
    int32_t getDay() const { return std::min(day_, daysInMonth(month_, year_)); }
    int32_t getMonth() const { return month_; }
    int32_t getYear() const { return year_; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    static int32_t daysInMonth(int32_t m, int32_t y) {
        static const int32_t N[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        const bool leap = y % 4 == 0 && (y % 100 != 0 || y % 400 == 0);
        return m == 2 && leap ? 29 : N[m-1];
    }
    // dia da semana do dia 1 (0 = domingo), calendario gregoriano
    static int32_t firstWeekday(int32_t m, int32_t y) {
        static const int32_t T[] = {0,3,2,5,0,3,5,1,4,6,2,4};
        if (m < 3) y -= 1;
        return (y + y/4 - y/100 + y/400 + T[m-1] + 1) % 7;
    }

    // Cabecalho (2 linhas) e 6 semanas: encolhe para caber na altura que o app deu.
    int32_t row() const { return std::min(pt(32), height() / 8); }
    int32_t titleHeight() const { return row() * 5 / 4; }
    void onClickAt(int32_t localX, int32_t localY) override {
        const int32_t rh = row(), head = 2*rh, side = pt(40);
        if (rh <= 0 || localX < 0 || localY < 0) return;
        if (localY < titleHeight()) {
            if (localX < side) stepMonth(-1);
            else if (localX >= width() - side) stepMonth(1);
            return;
        }
        const int32_t cw = width() / 7;
        if (localY < head || cw <= 0 || localX / cw >= 7) return;  // dias da semana ou sobra da borda
        const int32_t d = (localY - head) / rh * 7 + localX / cw + 1 - firstWeekday(month_, year_);
        if (d >= 1 && d <= daysInMonth(month_, year_)) { day_ = d; changed(); }
    }

    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        static const char* MONTHS[] = {"Jan","Fev","Mar","Abr","Mai","Jun","Jul","Ago","Set","Out","Nov","Dez"};
        static const char* DAYS[] = {"D","S","T","Q","Q","S","S"};
        uint8_t br,bg,bb,ba; unpackARGB(getBackgroundColor(), br,bg,bb,ba);
        canvas.fillRoundRect(absX, absY, width(), height(), pt(theme::kCardRadius), br,bg,bb,ba);
        const int32_t cw = width()/7, rh = row(), head = 2*rh, title = titleHeight(), side = pt(40);
        const float body = std::min((fpt(17)), rh*0.65f);
        const std::string header = std::string(MONTHS[month_-1]) + " " + std::to_string(year_);
        textCenter(canvas, header, absX, absY, width(), title, body, theme::kText, true);
        textCenter(canvas, "\xE2\x80\xB9", absX, absY, side, title, title*0.8f, theme::kBlue);
        textCenter(canvas, "\xE2\x80\xBA", absX+width()-side, absY, side, title, title*0.8f, theme::kBlue);
        for (int32_t i=0;i<7;i++) textCenter(canvas, DAYS[i], absX+i*cw, absY+title, cw, head-title, body*0.75f, theme::kPlaceholder);
        const int32_t first = firstWeekday(month_, year_), last = daysInMonth(month_, year_), chosen = getDay();
        for (int32_t d=1; d<=last; d++) {
            const int32_t cell = first + d - 1;
            const int32_t x = absX+cell%7*cw, y = absY+head+cell/7*rh;
            if (d == chosen) canvas.fillCircle(x+cw/2, y+rh/2, rh/2, acR_,acG_,acB_,255);
            textCenter(canvas, std::to_string(d), x, y, cw, rh, body, d == chosen ? theme::kWhite : theme::Color{txR_,txG_,txB_});
        }
    }
private:
    void stepMonth(int32_t by) {
        int32_t m = month_ + by, y = year_;
        if (m < 1) { m = 12; y--; }
        if (m > 12) { m = 1; y++; }
        if (y < 1 || y > 9999) return;
        month_ = m; year_ = y;
        changed();
    }
    void changed() { if (onChangedFn_) onChangedFn_(onChangedCtx_); }
    int32_t day_=1, month_=1, year_=2025;
    uint8_t txR_=0,txG_=0,txB_=0;
        uint8_t acR_=0,acG_=122,acB_=255;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
