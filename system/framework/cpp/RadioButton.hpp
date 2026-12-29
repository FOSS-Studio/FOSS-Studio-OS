// RadioButton.hpp - ported from RadioButton.java.
//
// GROUP EXCLUSIVITY - two modes, your choice per RadioButton:
//   - Default (exclusive=false): matches the original exactly -
//     select() only checks ITSELF, siblings in the same groupId are
//     untouched. This is what the Java source actually did (no
//     RadioGroup class exists there either).
//   - Opt-in (setExclusive(true)): real radio-group behavior - when
//     this button is selected, every OTHER RadioButton sharing the
//     same groupId gets unchecked automatically. Tracked via a small
//     static per-groupId registry, registered/unregistered
//     automatically as groupId/exclusive are set and on destruction -
//     no manual bookkeeping needed from the caller.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include "View.hpp"
#include "Theme.hpp"
#include "Canvas.hpp"
namespace rootos {
class RadioButton : public View {
public:
    RadioButton() = default;

    ~RadioButton() override {
        if (exclusive_ && !groupId_.empty()) unregisterFromGroup();
    }

    void setChecked(bool c) { checked_ = c; }
    bool isChecked() const { return checked_; }
    void setText(const std::string& t) { text_ = t; }
    void setTextColor(uint8_t r,uint8_t g,uint8_t b) { txR_=r;txG_=g;txB_=b; }
    void setCheckColor(uint8_t r,uint8_t g,uint8_t b) { ckR_=r;ckG_=g;ckB_=b; }

    void setGroupId(const std::string& g) {
        if (exclusive_ && !groupId_.empty()) unregisterFromGroup();
        groupId_ = g;
        if (exclusive_ && !groupId_.empty()) registerInGroup();
    }
    const std::string& getGroupId() const { return groupId_; }

    // Opt-in real group exclusivity - off by default (see class note).
    void setExclusive(bool e) {
        if (exclusive_ == e) return;
        if (exclusive_ && !groupId_.empty()) unregisterFromGroup();
        exclusive_ = e;
        if (exclusive_ && !groupId_.empty()) registerInGroup();
    }
    bool isExclusive() const { return exclusive_; }

    using ChangeCallback = void(*)(void*);
    void setOnChangedCallback(ChangeCallback cb, void* ctx) { onChangedFn_=cb; onChangedCtx_=ctx; }

    // Original behavior, unchanged: checks ITSELF only, fires callback.
    void select() {
        checked_ = true;
        if (onChangedFn_) onChangedFn_(onChangedCtx_);
    }

    // Real group behavior: unchecks every other RadioButton sharing
    // groupId_, then selects itself. Only call/reach this when
    // exclusive_ is on (see onClick()).
    void selectExclusive() {
        if (!groupId_.empty()) {
            auto range = groupRegistry().equal_range(groupId_);
            for (auto it = range.first; it != range.second; ++it) {
                if (it->second != this) it->second->setChecked(false);
            }
        }
        select();
    }

    void onClick() override {
        if (exclusive_) selectExclusive(); else select();
        View::onClick();
    }

    float ts() const { return textSize_ > 0 ? textSize_ : float(pt(17)); }
    void draw(Canvas& canvas, int32_t absX, int32_t absY) override {
        const int32_t r = pt(11), cx = absX + r, cy = absY + height()/2;
        canvas.strokeCircle(cx, cy, r, pt(1.5f), 198, 198, 200, 255);
        if (checked_) canvas.fillCircle(cx, cy, r - pt(4), ckR_, ckG_, ckB_, 255);
        textAt(canvas, text_, absX + r*2 + pt(8), absY, height(), ts(), {txR_, txG_, txB_});
    }
private:
    // Shared registry: groupId -> every exclusive-mode RadioButton
    // currently in that group. Static function-local (not a plain
    // static member) so it's safely constructed on first use no
    // matter the initialization order of translation units.
    static std::multimap<std::string, RadioButton*>& groupRegistry() {
        static std::multimap<std::string, RadioButton*> reg;
        return reg;
    }
    void registerInGroup() { groupRegistry().insert({groupId_, this}); }
    void unregisterFromGroup() {
        auto range = groupRegistry().equal_range(groupId_);
        for (auto it = range.first; it != range.second; ) {
            if (it->second == this) it = groupRegistry().erase(it);
            else ++it;
        }
    }

    bool checked_ = false;
    std::string text_;
    uint8_t txR_=0, txG_=0, txB_=0;
    float textSize_ = 0.0f;  // 0: tamanho do tema
    uint8_t ckR_=80, ckG_=140, ckB_=255;
    std::string groupId_;
    bool exclusive_ = false;
    ChangeCallback onChangedFn_=nullptr; void* onChangedCtx_=nullptr;
};
}
