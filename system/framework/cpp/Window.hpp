// Window.hpp
//
// A janela de um app: a arvore de Views, o Canvas onde ela e desenhada e a ligacao com o DDS
// (system/dds/client.h, docs/protocolo-dds.md). Uso:
//
//     Window w;
//     if (!w.connectToCompositor()) return 1;   // janela do tamanho da tela
//     w.addView(&botao);
//     while (w.isOpen()) w.step(100);
//
// Ainda nao ha: campo de texto (teclado na tela) nem arrastar para rolar.

#pragma once

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <utility>

#include "../../dds/client.h"
#include "Canvas.hpp"
#include "Theme.hpp"
#include "View.hpp"

namespace rootos {

class Window {
public:
    Window() = default;

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Apps add their top-level views here.
    void addView(View* view) {
        root_.addChild(view);
        invalidate();
    }

    // Conecta ao DDS e cria uma janela opaca do tamanho da tela. false: nada fica aberto.
    bool connectToCompositor(const char* socketPath = "/dev/socket/dds", int timeoutMs = 3000) {
        if (!dds_.connect_to(socketPath, timeoutMs)) return false;
        const DdsScreen screen = dds_.screen();
        win_ = dds_.create_window(screen.w, screen.h, kWinOpaque, timeoutMs);
        if (!win_) {
            dds_.close_conn();
            return false;
        }
        adoptSize();
        return true;
    }

    bool isOpen() const { return win_ != 0 && dds_.connected(); }
    void close() {
        if (isOpen()) dds_.destroy_window(win_);
        win_ = 0;
        dds_.close_conn();
    }

    // Cor do fundo (0xRRGGBB); a janela e opaca.
    void setBackground(uint32_t rgb) {
        background_ = rgb;
        invalidate();
    }

    // Pede um novo desenho: chame depois de mudar o estado de uma View.
    void invalidate() { dirty_ = true; }
    bool needsRender() const { return dirty_; }

    // O que o botao Voltar faz. Sem isto, fecha a janela.
    void setOnBack(std::function<void()> cb) { onBack_ = std::move(cb); }

    // Desenha a arvore e entrega o quadro. false: sem janela ou sem buffer livre agora (o pedido
    // de desenho continua valendo).
    bool render() {
        if (!isOpen() || !canvas_) return false;
        DdsClient::Buffer b;
        if (!dds_.acquire(win_, &b)) return false;
        const int32_t w = canvas_->width(), h = canvas_->height();
        if (b.w != uint32_t(w) || b.h != uint32_t(h)) return false;  // step() acerta o tamanho
        canvas_->fillRect(0, 0, w, h, uint8_t(background_ >> 16), uint8_t(background_ >> 8), uint8_t(background_), 255);
        root_.drawTree(*canvas_);
        int32_t size = 0;
        const unsigned char* px = canvas_->rawPixels(&size);
        if (!px) return false;
        for (int32_t y = 0; y < h; y++)
            std::memcpy(b.px + size_t(y) * b.stride, px + size_t(y) * size_t(w) * 4, size_t(w) * 4);
        if (!dds_.commit(win_, b.index, 0, 0, b.w, b.h)) return false;
        dirty_ = false;
        return true;
    }

    // Uma volta do app: desenha se preciso, espera ate timeoutMs e trata o que chegou.
    // false: a janela fechou ou o DDS caiu.
    bool step(int timeoutMs) {
        if (!isOpen()) return false;
        const bool waitingBuffer = dirty_ && !render();
        if (dds_.pump(waitingBuffer ? 5 : timeoutMs) < 0) {
            close();
            return false;
        }
        if (dds_.generation(win_) != generation_) adoptSize();  // buffers novos: redesenhar
        DdsClient::InputEvent ev;
        while (isOpen() && dds_.take_input(&ev)) handle(ev);
        if (isOpen() && dirty_) render();
        return isOpen();
    }

    // Toque em (x, y), em pixels da janela. true se uma View foi atingida.
    bool dispatchClick(int32_t x, int32_t y) {
        int32_t localX = 0, localY = 0;
        View* hit = root_.hitTestLocal(x, y, &localX, &localY);
        if (hit == nullptr) return false;
        hit->onClickAt(localX, localY);
        invalidate();
        return true;
    }

    int32_t width() const { return root_.width(); }
    int32_t height() const { return root_.height(); }
    View& rootView() { return root_; }
    float scale() const { return g_uiScale; }

private:
    void adoptSize() {
        generation_ = dds_.generation(win_);
        const int32_t w = int32_t(dds_.width(win_)), h = int32_t(dds_.height(win_));
        canvas_ = std::make_unique<Canvas>(w, h);
        g_uiScale = float(w) / 390.0f;
        root_.setSize(w, h);
        pressed_ = nullptr;
        invalidate();
    }

    void handle(const DdsClient::InputEvent& ev) {
        if (ev.win != win_ || ev.text) return;
        if (ev.key) {
            if (ev.a != kKeyBack || ev.b != kKeyDown) return;
            if (onBack_) {
                onBack_();
                invalidate();
            } else {
                close();
            }
            return;
        }
        // Um dedo por vez: clica quem recebeu o toque e a soltura.
        if (ev.b == kTouchDown && !pressed_) {
            finger_ = ev.a;
            int32_t lx = 0, ly = 0;
            pressed_ = root_.hitTestLocal(ev.x, ev.y, &lx, &ly);
            if (pressed_ && pressed_->showsPress()) {
                pressed_->setPressed(ly);
                invalidate();
            }
        } else if (pressed_ && ev.a == finger_ && ev.b == kTouchUp) {
            const bool same = root_.hitTest(ev.x, ev.y) == pressed_;
            pressed_ = nullptr;
            releasePress();
            if (same) dispatchClick(ev.x, ev.y);
        } else if (ev.a == finger_ && ev.b == kTouchCancel) {
            pressed_ = nullptr;
            releasePress();
        }
    }

    // Pela arvore, e nao por pressed_: a View pode ter sido destruida enquanto o dedo estava nela.
    void releasePress() {
        root_.clearPressed();
        invalidate();
    }

    DdsClient dds_;
    uint32_t win_ = 0;
    uint32_t generation_ = 0;
    uint32_t background_ = 0xFFFFFF;
    bool dirty_ = true;
    std::unique_ptr<Canvas> canvas_;
    View root_;
    View* pressed_ = nullptr;  // so para comparar; nunca e usado para chamar
    uint32_t finger_ = 0;
    std::function<void()> onBack_;
};

} // namespace rootos
