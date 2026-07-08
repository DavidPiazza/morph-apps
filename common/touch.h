// Lock-free contact bus: the control thread publishes normalized touch data
// into a fixed array of atomic slots; the audio thread reads them per block.
// Field updates are not atomic as a group — values are continuous controls,
// so a rare torn read across fields is inaudible. The slot id is stored last
// (release) so a freshly claimed slot is never seen with stale values.
#pragma once
#include <atomic>
#include <vector>
#include <sensel/morph.h>

static constexpr int MAX_TOUCH = 10;

struct TouchSlot {
    std::atomic<int>   id{-1};     // contact id, -1 = free
    std::atomic<float> x{0.5f};    // 0..1 across the pad (left..right)
    std::atomic<float> y{0.5f};    // 0..1 down the pad (top..bottom)
    std::atomic<float> force{0};   // 0..1 (~0..1500 g)
    std::atomic<float> area{0};    // 0..1 (~0..150 sensor elements)
    std::atomic<float> orient{0.5f}; // 0..1 (-90..+90 degrees)
};

inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

// Call only after Morph::poll() returned >= 0 (a fresh frame), otherwise a
// dropped frame would look like all fingers lifting.
inline void publishTouches(const std::vector<sensel::Contact>& cs, TouchSlot* slots,
                           float padW, float padH) {
    bool seen[MAX_TOUCH] = {};
    for (const sensel::Contact& c : cs) {
        if (c.state == 3 || c.state == 0) continue;          // END / invalid
        int at = -1, spare = -1;
        for (int i = 0; i < MAX_TOUCH; ++i) {
            int sid = slots[i].id.load(std::memory_order_relaxed);
            if (sid == c.id) { at = i; break; }
            if (spare < 0 && sid < 0) spare = i;
        }
        if (at < 0) at = spare;
        if (at < 0) continue;                                // out of slots
        seen[at] = true;
        TouchSlot& s = slots[at];
        s.x.store(clamp01(padW > 0 ? c.x / padW : 0.5f), std::memory_order_relaxed);
        s.y.store(clamp01(padH > 0 ? c.y / padH : 0.5f), std::memory_order_relaxed);
        s.force.store(clamp01(c.force / 1500.f), std::memory_order_relaxed);
        s.area.store(clamp01(c.area / 150.f), std::memory_order_relaxed);
        s.orient.store(clamp01((c.orientation + 90.f) / 180.f), std::memory_order_relaxed);
        s.id.store(c.id, std::memory_order_release);
    }
    for (int i = 0; i < MAX_TOUCH; ++i)
        if (!seen[i]) slots[i].id.store(-1, std::memory_order_relaxed);
}
