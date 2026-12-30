// View.hpp
//
// Base class for all UI components in Root OS.
// Manages geometry, visibility, parent-child hierarchy,
// recursive drawing, hit-testing, and click handling.
//
// COORDINATE MODEL: position (x_, y_) is RELATIVE to parent.
// drawTreeAt() accumulates absolute offsets as it descends the
// tree and passes the final (absX, absY) to draw(). This means
// child views are always positioned relative to whoever owns them;
// the traversal handles the math. hitTest() takes coordinates in
// the caller's coordinate space (parent's space) and converts to
// the child's local space before recursing.
//
// OWNERSHIP / LIFETIME: the tree structure (parent_/children_) does
// NOT own anything - addChild() only registers a pointer. Actual
// object lifetime is governed separately by an internal refcount
// (retain()/release()), which is what RootC's ARC (CodeGenVisitor)
// calls into. A View is born with refcount 1 (the creator's implicit
// reference) and is deleted when release() brings it to 0. If a View
// is released while still attached to a parent, it detaches itself
// from that parent first so the parent never holds a dangling
// pointer. This keeps the two concerns independent: the tree can be
// restructured freely without affecting lifetime, and ARC can drop
// the last reference to a widget without corrupting the tree it
// used to belong to.
//
// TESTED (confirmed by context): geometry, hierarchy, drawTree(),
// hitTest() with multiple scenarios, onClick()/setOnClick().
// Layout automatic (match_parent/wrap_content) is NOT implemented -
// only manual position/size via setPosition()/setSize().

#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "Canvas.hpp"

namespace rootos {

// Unpacks a 0xAARRGGBB color into r,g,b,a components - many components
// need to feed their inherited backgroundColor (or any other packed
// color field) into Canvas's r,g,b,a-based draw calls.
inline void unpackARGB(uint32_t argb, uint8_t& r, uint8_t& g, uint8_t& b, uint8_t& a) {
    a = static_cast<uint8_t>((argb >> 24) & 0xFF);
    r = static_cast<uint8_t>((argb >> 16) & 0xFF);
    g = static_cast<uint8_t>((argb >> 8) & 0xFF);
    b = static_cast<uint8_t>(argb & 0xFF);
}

class View {
public:
    View() = default;

    virtual ~View() {
        // We're going away - any children still attached would be left
        // holding a dangling parent_ pointer. We don't own them (their
        // own refcount governs whether they're still alive), so we
        // just orphan them rather than deleting or touching their data.
        for (View* child : children_) {
            child->parent_ = nullptr;
        }
    }

    // Non-copyable - identity matters (parent pointer, child list).
    View(const View&)            = delete;
    View& operator=(const View&) = delete;

    // ----------------------------------------------------------------
    // Reference counting - bridges to RootC's ARC (CodeGenVisitor).
    // Mirrors Core Foundation / COM: construction implies refcount 1,
    // owned by whoever created it. RootC's generated retain/release
    // calls (and setOnClick-style ownership transfers) call these
    // directly; C++-side tests/native code may also call them, or
    // simply let a stack/member View destruct normally (the refcount
    // is irrelevant to ordinary C++ destruction - it only matters for
    // heap-allocated Views whose lifetime RootC is managing).
    // ----------------------------------------------------------------
    void retain() { ++refcount_; }

    // Decrements the refcount; deletes this object once it reaches 0.
    // Detaches from any parent first, so the parent's child list never
    // ends up holding a pointer to freed memory.
    void release() {
        if (--refcount_ <= 0) {
            if (parent_) {
                parent_->removeChild(this);
            }
            delete this;
        }
    }

    int32_t refcount() const { return refcount_; }

    // ----------------------------------------------------------------
    // Geometry  (position is relative to parent)
    // ----------------------------------------------------------------
    void setPosition(int32_t x, int32_t y) { x_ = x; y_ = y; }
    void setSize(int32_t w, int32_t h)     { width_ = w; height_ = h; }

    int32_t x()      const { return x_; }
    int32_t y()      const { return y_; }
    int32_t width()  const { return width_; }
    int32_t height() const { return height_; }

    struct Rect { int32_t x, y, w, h; };
    Rect bounds() const { return { x_, y_, width_, height_ }; }

    // ----------------------------------------------------------------
    // Visibility
    // ----------------------------------------------------------------
    void setVisible(bool v) { visible_ = v; }
    bool isVisible()  const { return visible_; }

    // ----------------------------------------------------------------
    // Identity / state - mirrors fields every component inherits in
    // the original View.java (id, enabled, focused, alpha).
    // ----------------------------------------------------------------
    void setId(const std::string& id) { id_ = id; }
    const std::string& getId() const  { return id_; }

    void setEnabled(bool e) { enabled_ = e; }
    bool isEnabled() const  { return enabled_; }

    // NOTE: original View.java exposes isFocused() but no public
    // setFocused() - focus was presumably driven by a focus-manager
    // subsystem not yet ported. Exposing a setter here as a
    // placeholder until that subsystem exists.
    void setFocused(bool f) { focused_ = f; }
    bool isFocused() const  { return focused_; }

    // Clamped to [0,1], matching Math.max(0,Math.min(1,a)) in the
    // original setAlpha().
    void setAlpha(float a) {
        if (a < 0.0f) a = 0.0f;
        if (a > 1.0f) a = 1.0f;
        alpha_ = a;
    }
    float getAlpha() const { return alpha_; }

    // Packed ARGB (0xAARRGGBB), matching Paint.argb()/parseColor() in
    // the original. Alpha byte of 0 means "no background" - same
    // convention as View.java's draw(): only paints if
    // (backgroundColor>>24 & 0xFF) > 0.
    void setBackgroundColor(uint32_t argb) { backgroundColor_ = argb; }
    uint32_t getBackgroundColor() const    { return backgroundColor_; }

    // ----------------------------------------------------------------
    // Hierarchy
    // ----------------------------------------------------------------

    // Registers child under this view. child must not already have a
    // parent - silently ignored if it does (prevents double-add).
    void addChild(View* child) {
        if (!child || child->parent_ != nullptr) return;
        child->parent_ = this;
        children_.push_back(child);
    }

    // Unregisters child. Clears its parent pointer. No-op if not found.
    void removeChild(View* child) {
        if (!child) return;
        auto it = std::find(children_.begin(), children_.end(), child);
        if (it != children_.end()) {
            (*it)->parent_ = nullptr;
            children_.erase(it);
        }
    }

    View*                      parent()   const { return parent_; }
    const std::vector<View*>&  children() const { return children_; }

    // ----------------------------------------------------------------
    // Drawing
    // ----------------------------------------------------------------

    // Subclasses override this to paint themselves. Base behavior
    // (matching View.java's draw()): paint the background color if
    // its alpha byte is > 0. Subclasses that override this should
    // call View::draw(canvas, absX, absY) first to get background
    // painting for free, then add their own content on top - this is
    // exactly what Button does (see Button.hpp).
    // absX, absY are the view's absolute position on the canvas
    // (already accumulated from all ancestors by drawTreeAt).
    virtual void draw(Canvas& canvas, int32_t absX, int32_t absY) {
        if (!visible_) return;
        uint8_t bgAlpha = static_cast<uint8_t>((backgroundColor_ >> 24) & 0xFF);
        if (bgAlpha > 0) {
            uint8_t r = static_cast<uint8_t>((backgroundColor_ >> 16) & 0xFF);
            uint8_t g = static_cast<uint8_t>((backgroundColor_ >> 8) & 0xFF);
            uint8_t b = static_cast<uint8_t>(backgroundColor_ & 0xFF);
            canvas.fillRect(absX, absY, width_, height_, r, g, b, bgAlpha);
        }
    }

    // Public entry point called by Window::render().
    // Draws this view and its entire subtree onto the canvas.
    void drawTree(Canvas& canvas) {
        drawTreeAt(canvas, 0, 0);
    }

    // ----------------------------------------------------------------
    // Hit testing
    // ----------------------------------------------------------------

    // x, y are in the PARENT's coordinate space (same space as x_, y_).
    // Returns the deepest visible View whose bounds contain the point,
    // or nullptr if nothing was hit.
    // Children are checked in reverse insertion order so the last-added
    // child (drawn on top) wins when views overlap.
    View* hitTest(int32_t x, int32_t y) {
        if (!visible_) return nullptr;

        // Bounds check in parent space.
        if (x < x_ || x >= x_ + width_ ||
            y < y_ || y >= y_ + height_) {
            return nullptr;
        }

        // Convert to our own local coordinate space before recursing.
        // Subtract childOffset so a scrolled container's children get
        // hit-tested at their scrolled position (matches drawTreeAt).
        int32_t localX = x - x_ - childOffsetX();
        int32_t localY = y - y_ - childOffsetY();
        for (int i = static_cast<int>(children_.size()) - 1; i >= 0; --i) {
            View* hit = children_[i]->hitTest(localX, localY);
            if (hit) return hit;
        }
        return this;
    }

    // Same traversal as hitTest() above, but also writes out the
    // click's position LOCAL to whichever View gets hit (via
    // outLocalX/outLocalY) - needed for widgets that must know WHERE
    // within themselves they were tapped (which list item, which tab,
    // which grid cell...). Kept as a separate method rather than
    // changing hitTest() itself, so hitTest()'s already-tested
    // behavior/signature never changes. See onClickAt().
    View* hitTestLocal(int32_t x, int32_t y, int32_t* outLocalX, int32_t* outLocalY) {
        if (!visible_) return nullptr;
        if (x < x_ || x >= x_ + width_ || y < y_ || y >= y_ + height_) return nullptr;

        int32_t localX = x - x_ - childOffsetX();
        int32_t localY = y - y_ - childOffsetY();
        for (int i = static_cast<int>(children_.size()) - 1; i >= 0; --i) {
            View* hit = children_[i]->hitTestLocal(localX, localY, outLocalX, outLocalY);
            if (hit) return hit;
        }
        if (outLocalX) *outLocalX = x - x_;
        if (outLocalY) *outLocalY = y - y_;
        return this;
    }

    // ----------------------------------------------------------------
    // Click handling
    //
    // RootC callbacks use a plain C function pointer + an opaque
    // context pointer (the same pattern as GTK/SDL/libcurl-style C
    // APIs). This needs no RootC-side lookup table and no knowledge
    // of how RootC represents closures internally - as long as RootC
    // can produce a C function pointer and hand us a context pointer
    // (typically the closure's captured-environment struct), it works
    // regardless of RootC's calling convention or closure layout.
    // ----------------------------------------------------------------
    using ClickCallback = void (*)(void* context);

    // Called by Window::dispatchClick() after a successful hitTest().
    // Runs both a C++ lambda (if set via setOnClick) and a RootC
    // callback (if set via setOnClickCallback) - harmless if both or
    // neither are set.
    virtual void onClick() {
        if (onClickCb_) onClickCb_();
        if (onClickFn_) onClickFn_(onClickCtx_);
    }

    // C++ callers (tests, native components) set a lambda directly.
    void setOnClick(std::function<void()> cb) { onClickCb_ = std::move(cb); }

    // RootC callers register a function pointer + context here. The
    // context is opaque to View - it's whatever RootC needs to pass
    // back to itself to resolve/invoke the actual closure.
    void setOnClickCallback(ClickCallback cb, void* context) {
        onClickFn_  = cb;
        onClickCtx_ = context;
    }

    // Campo de texto: aceita o teclado. A Window acha o focado pela arvore, sem guardar ponteiro.
    virtual bool acceptsText() const { return false; }
    virtual void typeText(uint32_t codepoint) { (void)codepoint; }
    View* findFocused() {
        if (!visible_) return nullptr;
        if (focused_) return this;
        for (View* child : children_)
            if (View* f = child->findFocused()) return f;
        return nullptr;
    }
    void clearFocus() {
        focused_ = false;
        for (View* child : children_) child->clearFocus();
    }

    // Rolagem por arrasto: quem rola move o conteudo (dx, dy em pixels, como o dedo ao contrario) e
    // responde true se saiu do lugar. canScroll diz se ha o que rolar naquele eixo.
    virtual bool canScroll(bool vertical) const { (void)vertical; return false; }
    virtual bool scrollBy(int32_t dx, int32_t dy) { (void)dx; (void)dy; return false; }

    // Realce enquanto o dedo esta em cima; so quem tem showsPress() redesenha por isso.
    virtual bool showsPress() const { return false; }
    void setPressed(int32_t localY) { pressedY_ = localY; }
    void clearPressed() {
        pressedY_ = -1;
        for (View* child : children_) child->clearPressed();
    }

protected:
    int32_t pressedY_ = -1;  // y local do toque, ou -1

    // Extra offset applied ONLY when recursing into children (never to
    // this view's own draw() position) - lets a scrolling container
    // shift where its children appear/get hit-tested without
    // overriding the whole recursive traversal. Defaults to no offset,
    // so every existing component's behavior is unchanged unless it
    // explicitly overrides these (see ScrollView/HorizontalScrollView).
    virtual int32_t childOffsetX() const { return 0; }
    virtual int32_t childOffsetY() const { return 0; }
    virtual bool clipsChildren() const { return false; }
    // Desenhado depois dos filhos (barra de rolagem).
    virtual void drawOverlay(Canvas& canvas, int32_t absX, int32_t absY) { (void)canvas; (void)absX; (void)absY; }

public:

    // Called with the click's LOCAL coordinate (relative to this
    // view's own top-left) - use hitTestLocal() to get it. Default
    // just forwards to onClick(), so Button/CheckBox/etc that only
    // care "was I clicked" need no changes. Multi-item widgets
    // (ListView, GridView, TabView, Spinner, PopupMenu,
    // BottomNavigationBar, NavigationDrawer, Accordion) override this
    // instead, to work out which item/tab/cell/header the click
    // landed on.
    virtual void onClickAt(int32_t localX, int32_t localY) {
        (void)localX; (void)localY;
        onClick();
    }

private:
    // Recursive draw helper. offsetX/offsetY are the accumulated
    // absolute position of this view's parent on the canvas.
    void drawTreeAt(Canvas& canvas, int32_t offsetX, int32_t offsetY) {
        if (!visible_) return;
        int32_t absX = offsetX + x_;
        int32_t absY = offsetY + y_;
        draw(canvas, absX, absY);
        int32_t childBaseX = absX + childOffsetX();
        int32_t childBaseY = absY + childOffsetY();
        if (clipsChildren()) {
            ScopedClip clip(canvas, absX, absY, width_, height_);
            for (View* child : children_) child->drawTreeAt(canvas, childBaseX, childBaseY);
        } else {
            for (View* child : children_) child->drawTreeAt(canvas, childBaseX, childBaseY);
        }
        drawOverlay(canvas, absX, absY);
    }

    int32_t x_      = 0;
    int32_t y_      = 0;
    int32_t width_  = 0;
    int32_t height_ = 0;
    bool    visible_ = true;

    std::string id_;
    bool        enabled_  = true;
    bool        focused_  = false;
    float       alpha_    = 1.0f;
    uint32_t    backgroundColor_ = 0; // 0 = fully transparent, matches Paint.argb(0,0,0,0)

    int32_t refcount_ = 1;

    View*              parent_   = nullptr;
    std::vector<View*> children_;

    std::function<void()> onClickCb_;
    ClickCallback          onClickFn_  = nullptr;
    void*                  onClickCtx_ = nullptr;
};

} // namespace rootos
