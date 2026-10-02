// FrameLayout.hpp - ported from FrameLayout.java. The original
// reimplements its own children list; our View base already has one
// (addChild/children()), so this class needs nothing extra at all -
// it's just a plain View used as a transparent container. Kept as its
// own type (not literally "just use View") so RootC code can be
// explicit about intent and so a dedicated *_create() exists.
#pragma once
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class FrameLayout : public View {
public:
    FrameLayout() { setBackgroundColor(0); } // transparent, matches Paint.argb(0,0,0,0)
};
}
