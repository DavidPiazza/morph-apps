// Touch publisher for hydra: same lock-free atomic-slot idea as the common
// touch bus, plus per-contact rub velocity (for bowing) and tap detection
// (for strikes). The control thread owns the history; the audio thread only
// reads slots and consumes pending strikes with exchange().
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
#include <sensel/morph.h>

static constexpr int HMAX_TOUCH = 10;

struct HydraSlot {
    std::atomic<int>   id{-1};        // contact id, -1 = free
    std::atomic<float> x{0.5f};       // 0..1 across the pad
    std::atomic<float> y{0.5f};       // 0..1 down the pad
    std::atomic<float> force{0};      // 0..1 (~0..1500 g)
    std::atomic<float> area{0};       // 0..1 (~0..150 sensor elements)
    std::atomic<float> orient{0.5f};  // 0..1 (-90..+90 degrees)
    std::atomic<float> vel{0};        // 0..1 rub speed (1 ~ 250 mm/s)
    std::atomic<float> strike{0};     // pending tap energy; audio consumes via exchange(0)
};

class HydraTouchTracker {
public:
    // Call only after Morph::poll() returned >= 0 (a fresh frame).
    // dtSec: control-loop time since the previous publish.
    void publish(const std::vector<sensel::Contact>& cs, HydraSlot* slots,
                 float padW, float padH, float dtSec) {
        dtSec = std::min(0.05f, std::max(0.001f, dtSec));
        bool seen[HMAX_TOUCH] = {};
        for (const sensel::Contact& c : cs) {
            if (c.state == 3 || c.state == 0) continue;          // END / invalid
            int at = -1, spare = -1;
            for (int i = 0; i < HMAX_TOUCH; ++i) {
                int sid = slots[i].id.load(std::memory_order_relaxed);
                if (sid == c.id) { at = i; break; }
                if (spare < 0 && sid < 0) spare = i;
            }
            if (at < 0) at = spare;
            if (at < 0) continue;                                // out of slots
            seen[at] = true;
            HydraSlot& s = slots[at];
            float f01 = n01(c.force / 1500.f);

            if (s.id.load(std::memory_order_relaxed) != c.id) {  // fresh tap
                s.strike.store(0.4f + 0.6f * std::sqrt(f01), std::memory_order_relaxed);
                vel_[at] = 0.f;
            } else {
                float dx = c.x - px_[at], dy = c.y - py_[at];
                float mmps = std::sqrt(dx * dx + dy * dy) / dtSec;
                vel_[at] += 0.35f * (n01(mmps / 250.f) - vel_[at]);
            }
            px_[at] = c.x; py_[at] = c.y;

            s.x.store(n01(padW > 0 ? c.x / padW : 0.5f), std::memory_order_relaxed);
            s.y.store(n01(padH > 0 ? c.y / padH : 0.5f), std::memory_order_relaxed);
            s.force.store(f01, std::memory_order_relaxed);
            s.area.store(n01(c.area / 150.f), std::memory_order_relaxed);
            s.orient.store(n01((c.orientation + 90.f) / 180.f), std::memory_order_relaxed);
            s.vel.store(vel_[at], std::memory_order_relaxed);
            s.id.store(c.id, std::memory_order_release);         // publish id last
        }
        for (int i = 0; i < HMAX_TOUCH; ++i)
            if (!seen[i]) slots[i].id.store(-1, std::memory_order_relaxed);
    }

private:
    static float n01(float v) { return std::min(1.f, std::max(0.f, v)); }
    float px_[HMAX_TOUCH] = {}, py_[HMAX_TOUCH] = {}, vel_[HMAX_TOUCH] = {};
};
