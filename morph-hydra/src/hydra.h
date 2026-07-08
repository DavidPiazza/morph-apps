// morph-cauldron's bigger sibling: twelve delay lines tuned to the harmonic
// series of A (55 Hz), cross-coupled through a Householder matrix with a
// MORPHING nonlinearity (tanh -> wavefolder) and a slow breathing gain
// regulator inside the loop. Three self-oscillation regimes by total force:
// ring -> breathe (AGC limit cycle: it erupts and collapses on its own) ->
// sustained howl; crush it and the saturator folds into a scream. Heads are
// struck (tap), bowed (rub) or blown (pressure), and each head's output
// cross-modulates its neighbour's delay time at audio rate (twist a finger:
// chorus -> metallic FM chaos).
#pragma once
#include <atomic>
#include <cstdint>
#include <vector>
#include "hydra_touch.h"

class Hydra {
public:
    static constexpr int NHEAD = 12;

    explicit Hydra(int sampleRate);
    void render(float* out, uint32_t frames);   // interleaved stereo, RT-safe

    HydraSlot* touches() { return slots_; }
    float headLevel(int i) const { return led_[i].load(std::memory_order_relaxed); }
    float breath() const { return breathOut_.load(std::memory_order_relaxed); }  // 0..1 duck
    float energyLevel() const { return energyOut_.load(std::memory_order_relaxed); }

private:
    static constexpr int BUFLEN = 8192;         // power of two, > longest delay
    static constexpr int MASK   = BUFLEN - 1;

    struct Head {
        std::vector<float> buf;
        int   w = 0;
        float basePeriod = 0.f;     // samples at its harmonic
        float gRatio = 1.f;         // period ratio vs head 0: equalizes decay time
        float delay = 100.f;        // slewed read distance (samples)
        float pitchMult = 1.f, pitchTarget = 1.f;
        float outGain = 1.f;        // upper harmonics slightly tucked
        float lp = 0.f;             // in-loop damping filter state
        float dcx = 0.f, dcy = 0.f; // in-loop DC blocker state
        float lastRd = 0.f;         // previous output, cross-mod source
        float env = 0.f;            // LED level follower
    };

    struct Finger {                 // audio-thread side of one touch slot
        float breathLp = 0.f, breathBp = 0.f, breathFc = 0.05f, breathGain = 0.f;
        float bowLp = 0.f, bowBp = 0.f, bowFc = 0.05f, bowGain = 0.f;
        float pulseAmp = 0.f;       // mallet: raised-cosine pluck, one head period
        float pulsePhase = 0.f, pulseInc = 0.f;
        float burstEnv = 0.f;       // mallet noise sparkle
        float linePos = 0.f;        // 0..NHEAD-1, where energy enters
        uint32_t rng = 1;
    };

    void updateControls();          // block rate: touch slots -> targets

    int    sr_;
    Head   heads_[NHEAD];
    Finger fingers_[HMAX_TOUCH];
    HydraSlot slots_[HMAX_TOUCH];

    float g_ = 0.93f, gTarget_ = 0.93f;         // loop gain (the fire)
    float damp_ = 0.3f, dampTarget_ = 0.3f;     // in-loop brightness
    float fold_ = 0.f, foldTarget_ = 0.f;       // tanh -> wavefolder morph
    float xmod_ = 0.f, xmodTarget_ = 0.f;       // neighbour delay cross-mod depth
    // breathing = fatigue model: charges while loud under a finger, chokes the
    // loop when full, drains through a force-dependent pause, releases.
    float energy_ = 0.f, duck_ = 0.f;
    float fatigue_ = 0.f;
    bool  choking_ = false;
    bool  anyHeld_ = false;
    float duckMax_ = 0.3f;                      // duck depth, shrinks with force
    float chargeCoef_ = 0.f;                    // fixed: ~0.7 s of loudness to fill
    float drainCoef_ = 0.f;                     // pause length, force-dependent
    float duckRelCoef_ = 0.f;                   // recovery ramp, force-dependent
    float gSlew_, dSlew_, eCoef_, duckAtkCoef_, burstMul_;
    float dcxL_ = 0, dcyL_ = 0, dcxR_ = 0, dcyR_ = 0;
    float master_ = 0.f;
    std::atomic<float> led_[NHEAD];
    std::atomic<float> breathOut_{0.f};
    std::atomic<float> energyOut_{0.f};
};
