// SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
// Do evento cru do kernel (evdev) ao evento do DDS, sem tocar em arquivo nenhum: classifica um
// dispositivo pelos bitmaps do kernel e traduz o fluxo de eventos de cada um em toques (ids 0 a 9,
// coordenadas normalizadas 0 a 65535) e teclas. Quem le o dispositivo e quem fala com o DDS esta
// em inputd.cpp.
//
// Dispositivos que entende [P]:
//  - tela de toque multitoque protocolo B (ABS_MT_SLOT, ABS_MT_TRACKING_ID, ABS_MT_POSITION_X/Y);
//  - dispositivo de ponteiro absoluto de um dedo so (ABS_X e ABS_Y com BTN_TOUCH ou BTN_LEFT): o
//    tablet virtual do QEMU, por exemplo;
//  - teclado (EV_KEY com ESC, ENTER ou A).
// Nao entende ainda [?]: multitoque protocolo A, mouse e touchpad (movimento relativo), teclas
// de volume e energia (viram do systemui), joystick.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace evc {  // codigos do Linux (linux/input-event-codes.h) que o tradutor usa
constexpr uint16_t EV_SYN = 0, EV_KEY = 1, EV_ABS = 3;
constexpr uint16_t SYN_REPORT = 0, SYN_DROPPED = 3;
constexpr uint16_t ABS_X = 0, ABS_Y = 1, ABS_MT_SLOT = 0x2f, ABS_MT_POSITION_X = 0x35, ABS_MT_POSITION_Y = 0x36, ABS_MT_TRACKING_ID = 0x39;
constexpr uint16_t KEY_ESC = 1, KEY_ENTER = 28, KEY_A = 30, BTN_LEFT = 0x110, BTN_TOUCH = 0x14a;
constexpr uint16_t BTN_FIRST = 0x100, BTN_AFTER = 0x160;  // BTN_MISC ate BTN_GEAR_UP: botoes, nao teclas
constexpr uint16_t KEY_MAXCODE = 767;
}  // namespace evc

struct AbsRange {
    int32_t min = 0, max = 0;
};

struct DevCaps {
    bool keyboard = false;
    bool mt = false;  // multitoque protocolo B
    bool st = false;  // ponteiro absoluto de um dedo
    AbsRange x, y;    // eixos do toque (MT: POSITION_X e POSITION_Y; ST: ABS_X e ABS_Y)
    bool touch() const { return mt || st; }
};

struct EvBits {  // bitmaps do EVIOCGBIT, como o kernel devolve (bit i = byte i/8, bit i%8)
    const uint8_t* ev;
    size_t nev;
    const uint8_t* key;
    size_t nkey;
    const uint8_t* abs;
    size_t nabs;
};
bool bit_set(const uint8_t* bits, size_t nbytes, unsigned i);
// Preenche keyboard, mt e st (os intervalos dos eixos vem de quem chamou).
DevCaps classify(const EvBits& b);
// Valor de um eixo -> 0..65535 dentro do intervalo; fora dele fica no limite. Intervalo vazio: 0.
uint32_t normalize_axis(int32_t v, const AbsRange& r);

class TouchSink {
public:
    virtual ~TouchSink() {}
    virtual void touch(uint32_t id, uint32_t phase, uint32_t nx, uint32_t ny, uint64_t t_ns) = 0;  // phase: TouchPhase de msg.h
    virtual void key(uint32_t code, uint32_t state, uint64_t t_ns) = 0;                           // state: KeyState de msg.h
};

// Os dez ids de dedo sao do DDS inteiro: dois dispositivos de toque nunca usam o mesmo.
class IdPool {
public:
    IdPool();
    int alloc(int owner, int slot);       // id livre (o menor), ou -1 se os dez estao em uso
    void release(int id);
    void release_owner(int owner);
    uint32_t in_use() const;

private:
    struct E { bool used; int owner, slot; };
    E e_[10];
};

constexpr uint32_t kTrackSlots = 10;

class Tracker {
public:
    Tracker(const DevCaps& caps, int owner, IdPool* pool, TouchSink* sink);
    // Um evento do kernel. t_ns: quando aconteceu (CLOCK_MONOTONIC).
    void feed(uint16_t type, uint16_t code, int32_t value, uint64_t t_ns);
    // Os dedos que estao na tela viram CANCEL (dispositivo saiu, DDS caiu no meio).
    void cancel_all(uint64_t t_ns);
    // Esquece tudo sem avisar ninguem (o DDS acabou de conectar: nao sabe de dedo nenhum).
    void reset();
    uint32_t active() const;

private:
    struct Slot {
        bool active, start, stop, dirty, have_x, have_y;
        int32_t x, y;
        int gid;
    };
    void flush(uint64_t t);
    void pos(Slot& s, uint32_t* nx, uint32_t* ny) const;

    DevCaps caps_;
    int owner_;
    IdPool* pool_;
    TouchSink* sink_;
    Slot slot_[kTrackSlots];
    int cur_;
    bool dropped_;
};
