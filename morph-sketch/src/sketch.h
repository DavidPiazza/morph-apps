#pragma once
#include <atomic>
#include <cstdint>
#include "touch.h"

class Sketch {
public:
    static constexpr int NLED = 24;

    explicit Sketch(int sampleRate);
    void render(float* out, uint32_t frames);

    TouchSlot* touches() { return slots_; }
    float ledLevel(int i) const {
        return led_[i].load(std::memory_order_relaxed);
    }

private:
    TouchSlot slots_[MAX_TOUCH];
    std::atomic<float> led_[NLED];
    int sr_;
    float phase_[MAX_TOUCH] = {};
    float lastRaw_[MAX_TOUCH] = {};
};
