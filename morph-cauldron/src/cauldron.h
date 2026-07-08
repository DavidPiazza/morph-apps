// A self-oscillating feedback delay network "cauldron". Eight delay lines
// tuned to a chord, cross-coupled by a Householder matrix with tanh inside
// the loop. Fingers blow filtered noise into the network; total force pushes
// the loop gain past unity so the cauldron howls, bounded by the saturator.
// Each finger can grab a line and bend its pitch, or twist to warble it.
#pragma once
#include <atomic>
#include <cstdint>
#include <vector>
#include "touch.h"

class Cauldron {
public:
    static constexpr int NLINE = 8;

    explicit Cauldron(int sampleRate);
    void render(float* out, uint32_t frames);   // interleaved stereo, RT-safe

    TouchSlot* touches() { return slots_; }
    float lineLevel(int i) const { return led_[i].load(std::memory_order_relaxed); }

private:
    static constexpr int BUFLEN = 4096;         // power of two, > longest delay
    static constexpr int MASK   = BUFLEN - 1;

    struct Line {
        std::vector<float> buf;
        int   w = 0;
        float basePeriod = 0.f;     // samples at chord pitch
        float delay = 100.f;        // current read distance (slewed per sample)
        float pitchMult = 1.f, pitchTarget = 1.f;   // finger pitch bend
        float wobDepth = 0.f, wobTarget = 0.f;      // delay wobble (orientation)
        float lfoPhase = 0.f, lfoInc = 0.f;
        float lp = 0.f;             // in-loop damping filter state
        float dcx = 0.f, dcy = 0.f; // in-loop DC blocker state
        float env = 0.f;            // LED level follower
    };

    struct Exciter {                // per-finger noise source, audio-thread side
        float svfLp = 0.f, svfBp = 0.f;
        float fc = 0.05f;           // SVF coef (slewed at block rate)
        float gain = 0.f;           // slewed at block rate
        float linePos = 0.f;        // 0..NLINE-1, where the noise enters
        uint32_t rng = 0;
    };

    void updateControls();          // block rate: touch slots -> targets

    int     sr_;
    Line    lines_[NLINE];
    Exciter exc_[MAX_TOUCH];
    TouchSlot slots_[MAX_TOUCH];

    float g_ = 0.90f, gTarget_ = 0.90f;   // global loop gain (the "heat")
    float damp_ = 0.3f, dampTarget_ = 0.3f;
    float gSlew_, dSlew_, pitchSlew_;
    float dcxL_ = 0, dcyL_ = 0, dcxR_ = 0, dcyR_ = 0;
    float master_ = 0.f;
    std::atomic<float> led_[NLINE];
};
