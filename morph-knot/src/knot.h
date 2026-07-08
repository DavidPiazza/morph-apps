// A mutable feedback-delay graph excited by deterministic pulse trains. The
// delay modulation is produced by complex-valued functions whose coefficients
// are steered by Sensel Morph data; the control thread only publishes
// normalized touch values into the common atomic slots.
#pragma once
#include <atomic>
#include <cstdint>
#include <vector>
#include "touch.h"

class Knot {
public:
    static constexpr int NNODE = 16;
    static constexpr int NLED  = 32;

    explicit Knot(int sampleRate);
    void render(float* out, uint32_t frames);   // interleaved stereo, RT-safe

    TouchSlot* touches() { return slots_; }
    float ledLevel(int i) const { return led_[i].load(std::memory_order_relaxed); }

private:
    static constexpr int BUFLEN = 65536;        // power of two, > longest delay
    static constexpr int MASK   = BUFLEN - 1;

    struct Node {
        std::vector<float> buf;
        int   w = 0;
        float baseDelay = 500.f;
        float delay = 500.f, delayTarget = 500.f;
        float pull = 0.f, pullTarget = 0.f;
        float modPhase = 0.f, modInc = 0.f;
        float lp = 0.f;
        float resHzBase = 220.f;
        float resFc = 0.05f, resFcTarget = 0.05f;
        float resAmt = 0.12f, resAmtTarget = 0.12f;
        float resLp = 0.f, resBp = 0.f;
        float dcx = 0.f, dcy = 0.f;
        float lastRd = 0.f;
        float env = 0.f;
    };

    struct PulseTrain {
        int   id = -1;
        bool  held = false;
        float pos = 0.f;              // 0..NNODE-1
        float spread = 1.f;           // nodes
        float amp = 0.f, ampTarget = 0.f;
        float phase = 0.f;
        float inc = 0.001f, incTarget = 0.001f;
        float width = 0.04f, widthTarget = 0.04f;
        float skew = 0.f, skewTarget = 0.f;
    };

    void updateControls();            // block rate: touch slots -> targets

    int       sr_;
    Node      nodes_[NNODE];
    PulseTrain pulses_[MAX_TOUCH];
    TouchSlot slots_[MAX_TOUCH];

    float g_ = 0.86f, gTarget_ = 0.86f;
    float color_ = 0.2f, colorTarget_ = 0.2f;
    float scatter_ = 0.15f, scatterTarget_ = 0.15f;
    float tear_ = 0.f, tearTarget_ = 0.f;
    float fold_ = 0.f, foldTarget_ = 0.f;
    float modDepth_ = 2.f, modDepthTarget_ = 2.f;
    float funcRate_ = 0.3f, funcRateTarget_ = 0.3f;
    float gSlew_ = 0.f, delaySlew_ = 0.f, slowSlew_ = 0.f;

    float c1r_ = 0.35f, c1i_ = 0.05f, c1rTarget_ = 0.35f, c1iTarget_ = 0.05f;
    float c2r_ = 0.10f, c2i_ = 0.20f, c2rTarget_ = 0.10f, c2iTarget_ = 0.20f;
    float c3r_ = 0.05f, c3i_ = 0.02f, c3rTarget_ = 0.05f, c3iTarget_ = 0.02f;
    float pr_  = 0.10f, pi_  = 0.00f, prTarget_  = 0.10f, piTarget_  = 0.00f;
    float dcxL_ = 0.f, dcyL_ = 0.f, dcxR_ = 0.f, dcyR_ = 0.f;
    float master_ = 0.f;
    std::atomic<float> led_[NLED];
};
