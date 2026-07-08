// A swarm of audio-rate Lorenz attractors, one per finger, coupled through a
// mean field. Each oscillator's time scale is a pitch, its rho parameter sets
// how chaotic it is, and force pulls the swarm into synchrony. The audio
// thread owns all oscillator state; control only touches the atomic slots.
#pragma once
#include <atomic>
#include <cstdint>
#include "touch.h"

class Strange {
public:
    static constexpr int NLED = 24;

    explicit Strange(int sampleRate);
    void render(float* out, uint32_t frames);   // interleaved stereo, RT-safe

    TouchSlot* touches() { return slots_; }
    float ledLevel(int i) const { return led_[i].load(std::memory_order_relaxed); }

private:
    struct Osc {
        int    id = -1;                 // owning contact id, -1 = idle
        bool   held = false;
        double x = 1.0, y = 1.0, z = 25.0;   // Lorenz state
        float  env = 0.f;
        float  f = 110.f, targetF = 110.f;   // dominant frequency (time scale)
        float  rho = 28.f, targetRho = 28.f; // chaos parameter
        float  cpl = 0.f, targetCpl = 0.f;   // pull toward the swarm mean
        float  tone = 0.5f, targetTone = 0.5f; // bandpass focus vs raw chaos
        float  pan = 0.5f, targetPan = 0.5f;
        float  spinRate = 0.f, spinPhase = 0.f;
        float  svfLp = 0.f, svfBp = 0.f;     // tracking bandpass state
        float  lastOut = 0.f;                // previous normalized output (mean field)
        float  ledAbs = 0.f;
        float  padX = 0.5f;                  // for the LED display
    };

    void syncOscs();                    // block rate: touch slots -> oscillators

    int    sr_;
    Osc    osc_[MAX_TOUCH];
    TouchSlot slots_[MAX_TOUCH];
    float  atkCoef_, relMul_, slew_;
    float  gainNorm_ = 0.5f;            // 0.5 / sqrt(active), block rate
    float  dcxL_ = 0, dcyL_ = 0, dcxR_ = 0, dcyR_ = 0;
    float  master_ = 0.f;
    uint32_t rng_ = 0xBADC0FFEu;
    std::atomic<float> led_[NLED];
};
