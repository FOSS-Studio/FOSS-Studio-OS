// Window.hpp
//
// Root container for a View tree. Owns the Canvas (pixel buffer) and
// the DDSClient (connection to the compositor). Drives the
// draw -> send-to-compositor cycle, and dispatches touch input by
// hit-testing against its View tree.
//
// NOT YET TESTED end-to-end - depends on Canvas (untested with real
// fonts) and DDSClient (untested against a live dds.c process).
// The individual pieces (View hit testing, render.c pixel drawing,
// dds.c validation) are each tested in isolation, but the full chain
// through Window has not been run together yet.

#pragma once

#include "View.hpp"
#include "Canvas.hpp"
#include "DDSClient.hpp"

namespace rootos {

class Window {
public:
    Window(int32_t width, int32_t height, int32_t zOrder = 0)
        : width_(width), height_(height), zOrder_(zOrder),
          canvas_(width, height) {
        root_.setSize(width, height);
    }

    // Apps add their top-level views here. Window itself doesn't
    // draw anything beyond what's in this root view's subtree.
    void addView(View* view) {
        root_.addChild(view);
    }

    bool connectToCompositor(const std::string& socketPath = "/tmp/dds.sock") {
        return ddsClient_.connect(socketPath);
    }

    // Renders the current View tree into the canvas, then sends the
    // resulting pixels to the compositor. Call this once per frame
    // (e.g. after any state change that needs to be reflected on
    // screen - this is not an automatic redraw loop, the caller
    // decides when a redraw is needed).
    bool render() {
        root_.drawTree(canvas_);

        int32_t dataSize;
        unsigned char* pixels = canvas_.rawPixels(&dataSize);
        if (pixels == nullptr) {
            return false;
        }

        return ddsClient_.sendFrame(x_, y_, zOrder_, width_, height_, pixels, dataSize);
    }

    void setPosition(int32_t x, int32_t y) {
        x_ = x;
        y_ = y;
    }

    // Dispatches a touch/click at the given coordinates (relative to
    // this window's own origin) to whichever View in the tree was
    // hit. If that view has an onClick handler/override, it runs.
    // Returns true if something was hit and clicked, false if the
    // tap landed outside everything.
    bool dispatchClick(int32_t x, int32_t y) {
        View* hit = root_.hitTest(x, y);
        if (hit == nullptr) {
            return false;
        }
        hit->onClick();
        return true;
    }

    Canvas& canvas() { return canvas_; }
    View& rootView() { return root_; }

private:
    int32_t width_;
    int32_t height_;
    int32_t x_ = 0;
    int32_t y_ = 0;
    int32_t zOrder_;

    Canvas canvas_;
    DDSClient ddsClient_;
    View root_;
};

} // namespace rootos
