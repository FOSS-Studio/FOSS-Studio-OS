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
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cmath>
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
        if (fling_ != 0 && timeoutMs > 16) timeoutMs = 16;
        if (dds_.pump(waitingBuffer ? 5 : timeoutMs) < 0) {
            close();
            return false;
        }
        if (dds_.generation(win_) != generation_) adoptSize();  // buffers novos: redesenhar
        DdsClient::InputEvent ev;
        while (isOpen() && dds_.take_input(&ev)) handle(ev);
        stepFling();
        if (isOpen()) syncKeyboard();
        if (isOpen() && dirty_) render();
        return isOpen();
    }

    // Toque em (x, y), em pixels da janela. true se uma View foi atingida.
    bool dispatchClick(int32_t x, int32_t y) {
        int32_t localX = 0, localY = 0;
        View* hit = root_.hitTestLocal(x, y, &localX, &localY);
        if (hit == nullptr) return false;
        // tocar num campo abre o teclado; tocar fora dele fecha
        root_.clearFocus();
        if (hit->acceptsText()) hit->setFocused(true);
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
        dragging_ = false;
        fling_ = 0;
        invalidate();
    }

    void handle(const DdsClient::InputEvent& ev) {
        if (ev.win != win_) return;
        if (ev.text) {
            if (View* f = root_.findFocused()) {
                f->typeText(ev.a);
                if (ev.a == kTextEnter) root_.clearFocus();
                invalidate();
            }
            return;
        }
        if (ev.key) {
            if (ev.a != kKeyBack || ev.b != kKeyDown) return;
            if (root_.findFocused()) {  // Voltar fecha o teclado primeiro
                root_.clearFocus();
                invalidate();
                return;
            }
            if (onBack_) {
                onBack_();
                invalidate();
            } else {
                close();
            }
            return;
        }
        // Um dedo por vez: clica quem recebeu o toque e a soltura; se arrastar, rola e nao clica.
        if (ev.b == kTouchDown && !pressed_ && !dragging_) {
            finger_ = ev.a;
            fling_ = 0;
            speed_ = 0;
            startX_ = lastX_ = ev.x;
            startY_ = lastY_ = ev.y;
            lastMs_ = nowMs();
            int32_t lx = 0, ly = 0;
            pressed_ = root_.hitTestLocal(ev.x, ev.y, &lx, &ly);
            if (pressed_ && pressed_->showsPress()) {
                pressed_->setPressed(ly);
                invalidate();
            }
        } else if (ev.a == finger_ && ev.b == kTouchMove && (pressed_ || dragging_)) {
            drag(ev.x, ev.y);
        } else if (dragging_ && ev.a == finger_ && (ev.b == kTouchUp || ev.b == kTouchCancel)) {
            dragging_ = false;
            // soltou em movimento: continua deslizando
            if (ev.b == kTouchUp && nowMs() - lastMs_ < 100 && std::abs(speed_) > pt(1) / 8.0f) fling_ = speed_;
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

    // Pede ou dispensa o teclado conforme o foco (pagina escondida tambem solta) e sobe a tela
    // quando ele cobriria o campo.
    void syncKeyboard() {
        View* f = root_.findFocused();
        if ((f != nullptr) != keyboard_) {
            keyboard_ = f != nullptr;
            if (!keyboard_) root_.clearFocus();
            dds_.text_focus(win_, keyboard_);
            invalidate();
        }
        int32_t lift = 0;
        const int32_t covered = f ? int32_t(dds_.keyboard_height(win_)) : 0;
        if (covered > 0) {
            int32_t bottom = f->height();
            for (View* v = f; v != &root_ && v; v = v->parent()) bottom += v->y();
            lift = std::max(0, std::min(covered, bottom + pt(12) - (root_.height() - covered)));
        }
        if (root_.y() != -lift) {
            root_.setPosition(0, -lift);
            invalidate();
        }
    }

    static int64_t nowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Quem rola embaixo do ponto onde o dedo encostou. Procurado de novo a cada passo: guardar o
    // ponteiro seria perigoso se o app destruir a View no meio do arrasto.
    View* scrollerAt(bool vertical) {
        View* v = root_.hitTest(startX_, startY_);
        while (v && !v->canScroll(vertical)) v = v->parent();
        return v;
    }

    void drag(int32_t x, int32_t y) {
        if (!dragging_) {
            const int32_t dx = std::abs(x - startX_), dy = std::abs(y - startY_);
            if (dx < pt(8) && dy < pt(8)) return;
            vertical_ = dy >= dx;
            if (!scrollerAt(vertical_)) return;  // nada para rolar: continua valendo como toque
            dragging_ = true;
            pressed_ = nullptr;
            releasePress();
        }
        const int32_t delta = vertical_ ? lastY_ - y : lastX_ - x;
        const int64_t now = nowMs();
        if (now > lastMs_) speed_ = float(delta) / float(now - lastMs_);  // pixels por ms
        lastX_ = x;
        lastY_ = y;
        lastMs_ = now;
        scroll(delta);
    }

    bool scroll(int32_t delta) {
        View* v = scrollerAt(vertical_);
        if (!v || !v->scrollBy(vertical_ ? 0 : delta, vertical_ ? delta : 0)) return false;
        invalidate();
        return true;
    }

    void stepFling() {
        if (fling_ == 0) return;
        const int64_t now = nowMs();
        const int32_t dt = int32_t(std::min<int64_t>(now - lastMs_, 100));
        const int32_t delta = int32_t(fling_ * float(dt));
        if (delta == 0 && dt < 16) return;
        lastMs_ = now;
        fling_ *= std::pow(0.996f, float(dt));
        if (!scroll(delta) || std::abs(fling_) < 0.05f) fling_ = 0;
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
    int32_t startX_ = 0, startY_ = 0, lastX_ = 0, lastY_ = 0;
    int64_t lastMs_ = 0;
    float speed_ = 0, fling_ = 0;
    bool dragging_ = false, vertical_ = true;
    bool keyboard_ = false;
    std::function<void()> onBack_;
};

} // namespace rootos
