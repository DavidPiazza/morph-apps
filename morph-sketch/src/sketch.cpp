#include "sketch.h"
#include <algorithm>
#include <cmath>

static constexpr float PI = 3.14159265f;
static constexpr float AMP = 0.2f;
static constexpr float FM_DEPTH_OCT = 1.5f; // was 1.5f

Sketch::Sketch(int sampleRate) : sr_(sampleRate) {
    for (auto& l : led_) {
        l.store(0.f, std::memory_order_relaxed);
    }
}

void Sketch::render(float* out, uint32_t frames) {
    int active[MAX_TOUCH] = {};
    float hz[MAX_TOUCH] = {};
    float pan[MAX_TOUCH] = {};
    float force[MAX_TOUCH] = {};
    int activeCount = 0;

    for (int i = 0; i < MAX_TOUCH; ++i) {
        int id = slots_[i].id.load(std::memory_order_acquire);
        if (id < 0) {
            lastRaw_[i] = 0.f;
            continue;
        }

        float x = slots_[i].x.load(std::memory_order_relaxed);
        float y = slots_[i].y.load(std::memory_order_relaxed);
        float f = slots_[i].force.load(std::memory_order_relaxed);

        active[activeCount++] = i;
        hz[i] = 110.f * std::pow(2.f, (1.f - y) * 3.f);
        pan[i] = x;
        force[i] = f;
    }

    for (uint32_t n = 0; n < frames; ++n) {
        float L = 0.f;
        float R = 0.f;
        float prevRaw[MAX_TOUCH] = {};

        for (int a = 0; a < activeCount; ++a) {
            int i = active[a];
            prevRaw[i] = lastRaw_[i];
        }

        for (int a = 0; a < activeCount; ++a) {
            int i = active[a];
            int modulator = active[(a + 1) % activeCount];
            float mod = prevRaw[modulator] * force[modulator];
            float instHz = hz[i] * std::pow(2.f, mod * FM_DEPTH_OCT);

            phase_[i] += instHz / static_cast<float>(sr_);
            if (phase_[i] >= 1.f) {
                phase_[i] -= 1.f;
            }

            float raw = std::sin(phase_[i] * 2.f * PI);
            lastRaw_[i] = raw;

            float s = raw * force[i] * AMP;
            L += s * (1.f - pan[i]);
            R += s * pan[i];
        }

        out[2 * n] = std::tanh(L);
        out[(2 * n) + 1] = std::tanh(R);
    }

    for (int i = 0; i < NLED; ++i) {
        led_[i].store(0.1f, std::memory_order_relaxed);
    }
}