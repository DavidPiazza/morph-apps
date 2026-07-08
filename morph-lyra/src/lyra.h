// Scanned synthesis on the Morph: fingers deform a simulated mass-spring
// string; audio-rate scan heads read the string as a living wavetable.
// The audio thread owns the physics and all voices; the control thread only
// writes the atomic touch slots and reads the atomic LED levels.
#pragma once
#include <atomic>
#include <cstdint>
#include "touch.h"

class Lyra {
public:
    static constexpr int NLED = 24;

    explicit Lyra(int sampleRate);
    void render(float* out, uint32_t frames);   // interleaved stereo, RT-safe

    TouchSlot* touches() { return slots_; }
    float ledLevel(int i) const { return led_[i].load(std::memory_order_relaxed); }

private:
    static constexpr int N      = 96;    // string masses (also the wavetable size)
    static constexpr int SUBDIV = 16;    // one physics step every SUBDIV samples
    static constexpr int NVOICE = MAX_TOUCH;

    struct Voice {
        int    id = -1;                    // owning contact id, -1 = idle
        bool   held = false;
        float  env = 0.f;
        double phaseA = 0.0, phaseB = 0.0; // scan heads, in cells [0, N)
        float  freq = 110.f, targetFreq = 110.f;
        float  detune = 0.f;               // head B rate offset (orientation)
        float  pan = 0.5f;
        float  fx = 0.5f, fforce = 0.f, farea = 0.f;   // physics-side finger state
    };

    void  syncVoices();      // block rate: touch slots -> voices
    void  physicsStep();     // one explicit mass-spring update
    float scanWrap(double phase) const;   // cubic read of u_ with wraparound

    int    sr_;
    float  u_[N] = {}, v_[N] = {};        // displacement, velocity
    Voice  voices_[NVOICE];
    TouchSlot slots_[MAX_TOUCH];
    int    subCount_ = 0;
    float  atkCoef_, relMul_, glideCoef_;
    float  dcxL_ = 0, dcyL_ = 0, dcxR_ = 0, dcyR_ = 0;   // DC blocker state
    float  master_ = 0.f;                 // startup fade-in
    std::atomic<float> led_[NLED];
};
