// Traducao de WindowCAPI.hpp para Window.hpp; sem logica propria.
#include "WindowCAPI.hpp"
#include "Window.hpp"

using rootos::Canvas;
using rootos::View;
using rootos::Window;

namespace {
inline Window* toWindow(uint64_t h) { return reinterpret_cast<Window*>(h); }
}  // namespace

extern "C" {

uint64_t window_create(void) { return reinterpret_cast<uint64_t>(new Window()); }
void window_destroy(uint64_t h) {
    if (Window* w = toWindow(h)) {
        w->close();
        delete w;
    }
}
int32_t window_connect(uint64_t h, const char* socketPath) {
    Window* w = toWindow(h);
    if (!w) return 0;
    // Inter; a DejaVu fica de reserva para simbolos (e de principal se a Inter faltar).
    if (!Canvas::loadFont("/system/framework/Inter-Regular.ttf"))
        Canvas::loadFont("/system/framework/DejaVuSans.ttf");
    Canvas::loadFace(1, "/system/framework/Inter-SemiBold.ttf");
    Canvas::loadFace(2, "/system/framework/DejaVuSans.ttf");
    return w->connectToCompositor(socketPath ? socketPath : "/dev/socket/dds") ? 1 : 0;
}
void window_add_view(uint64_t h, uint64_t view) {
    Window* w = toWindow(h);
    if (w && view) w->addView(reinterpret_cast<View*>(view));
}
void window_set_background(uint64_t h, uint32_t rgb) {
    if (Window* w = toWindow(h)) w->setBackground(rgb);
}
void window_set_on_back(uint64_t h, WindowBackCallback callback, void* context) {
    Window* w = toWindow(h);
    if (!w) return;
    if (callback) w->setOnBack([callback, context] { callback(context); });
    else w->setOnBack(nullptr);
}
void window_invalidate(uint64_t h) {
    if (Window* w = toWindow(h)) w->invalidate();
}
int32_t window_step(uint64_t h, int32_t timeoutMs) {
    Window* w = toWindow(h);
    return w && w->step(timeoutMs) ? 1 : 0;
}
void window_close(uint64_t h) {
    if (Window* w = toWindow(h)) w->close();
}
int32_t window_width(uint64_t h) {
    Window* w = toWindow(h);
    return w ? w->width() : 0;
}
int32_t window_height(uint64_t h) {
    Window* w = toWindow(h);
    return w ? w->height() : 0;
}
float window_scale(uint64_t h) {
    Window* w = toWindow(h);
    return w ? w->scale() : 1.0f;
}
int32_t components_load_font(const char* path) { return path && Canvas::loadFont(path) ? 1 : 0; }

}  // extern "C"
