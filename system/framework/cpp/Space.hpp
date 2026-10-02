// Space.hpp - ported from Space.java. Invisible spacer, draws nothing
// at all (not even background) - matches the original exactly.
#pragma once
#include "View.hpp"
#include "Canvas.hpp"
namespace rootos {
class Space : public View {
public:
    Space() = default;
    void draw(Canvas&, int32_t, int32_t) override {}
};
}
