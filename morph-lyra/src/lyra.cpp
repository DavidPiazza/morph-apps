#include "lyra.h"
#include <algorithm>
#include <cmath>

// String physics (per step, dt = 1). Explicit integration is stable for
// KSPRING < 0.25; these values give slow, watery wave propagation at the
// SUBDIV rate (~3 kHz) so the LEDs visibly show waves crossing the string.
static constexpr float KSPRING  = 0.10f;    // neighbour coupling
static constexpr float CRESTORE = 0.0004f;  // centering spring (flattens the string)
static constexpr float DAMP     = 0.004f;   // velocity damping (ring-out ~seconds)
static constexpr float KFINGER  = 0.03f;    // finger-to-string spring
static constexpr float NONLIN   = 8.f;      // cubic stiffening: bumps sharpen as they grow

// A minor pentatonic, two octaves + root on top. y (top of pad = high) picks
// the degree; the scan-head rate through the wavetable sets the pitch.
static constexpr int   PENTA[5] = { 0, 3, 5, 7, 10 };
static constexpr float ROOT_HZ  = 110.f;    // A2

Lyra::Lyra(int sampleRate) : sr_(sampleRate) {
    atkCoef_   = 1.f - std::exp(-1.f / (0.005f * sr_));   // 5 ms attack
    relMul_    = std::exp(-1.f / (2.0f * sr_));           // 2 s release
    glideCoef_ = 1.f - std::exp(-1.f / (0.015f * sr_));   // 15 ms pitch glide
    for (auto& l : led_) l.store(0.f, std::memory_order_relaxed);
}

static float quantizePitch(float y01) {
    int deg = (int)((1.f - y01) * 10.999f);               // 0..10, top = high
    deg = std::min(10, std::max(0, deg));
    int st = PENTA[deg % 5] + 12 * (deg / 5);
    return ROOT_HZ * std::pow(2.f, st / 12.f);
}

void Lyra::syncVoices() {
    bool claimed[NVOICE] = {};
    for (int si = 0; si < MAX_TOUCH; ++si) {
        int cid = slots_[si].id.load(std::memory_order_acquire);
        if (cid < 0) continue;
        // find the voice already following this contact, else the quietest idle one
        int at = -1, spare = -1; float spareEnv = 1e9f;
        for (int vi = 0; vi < NVOICE; ++vi) {
            if (voices_[vi].id == cid) { at = vi; break; }
            if (!claimed[vi] && !voices_[vi].held && voices_[vi].env < spareEnv) {
                spare = vi; spareEnv = voices_[vi].env;
            }
        }
        if (at < 0) at = spare;
        if (at < 0) continue;
        claimed[at] = true;
        Voice& v = voices_[at];
        v.id = cid;
        v.held = true;
        v.targetFreq = quantizePitch(slots_[si].y.load(std::memory_order_relaxed));
        if (v.env < 1e-4f) v.freq = v.targetFreq;          // fresh note: no glide-in
        v.detune = (slots_[si].orient.load(std::memory_order_relaxed) - 0.5f) * 0.04f;
        v.pan    = slots_[si].x.load(std::memory_order_relaxed);
        v.fx     = slots_[si].x.load(std::memory_order_relaxed);
        v.fforce = slots_[si].force.load(std::memory_order_relaxed);
        v.farea  = slots_[si].area.load(std::memory_order_relaxed);
    }
    for (int vi = 0; vi < NVOICE; ++vi)
        if (!claimed[vi]) voices_[vi].held = false;        // lifted: release
}

void Lyra::physicsStep() {
    float F[N] = {};
    for (const Voice& vc : voices_) {
        if (vc.id < 0 || !vc.held) continue;
        float center = vc.fx * (N - 1);
        float width  = 2.f + vc.farea * 10.f;
        float target = vc.fforce * 1.2f;                   // finger displacement target
        int lo = (int)std::max(1.f, center - 3.f * width);
        int hi = (int)std::min((float)(N - 2), center + 3.f * width);
        for (int i = lo; i <= hi; ++i) {
            float d = (i - center) / width;
            F[i] += KFINGER * std::exp(-0.5f * d * d) * (target - u_[i]);
        }
    }
    for (int i = 1; i < N - 1; ++i) {
        float lap = u_[i - 1] - 2.f * u_[i] + u_[i + 1];
        float restore = CRESTORE * (1.f + NONLIN * u_[i] * u_[i]) * u_[i];
        v_[i] += KSPRING * lap - restore - DAMP * v_[i] + F[i];
    }
    for (int i = 1; i < N - 1; ++i) {
        u_[i] += v_[i];
        if (u_[i] >  2.5f) { u_[i] =  2.5f; v_[i] = 0.f; }  // hard safety rail
        if (u_[i] < -2.5f) { u_[i] = -2.5f; v_[i] = 0.f; }
    }
}

float Lyra::scanWrap(double phase) const {
    int    i = (int)phase;
    float  f = (float)(phase - i);
    // both string ends are pinned to 0, so wraparound is C0-continuous
    const float xm = u_[(i - 1 + N) % N];
    const float x0 = u_[i % N];
    const float x1 = u_[(i + 1) % N];
    const float x2 = u_[(i + 2) % N];
    return x0 + 0.5f * f * (x1 - xm + f * (2*xm - 5*x0 + 4*x1 - x2 + f * (3*(x0 - x1) + x2 - xm)));
}

void Lyra::render(float* out, uint32_t frames) {
    syncVoices();

    for (uint32_t n = 0; n < frames; ++n) {
        if (subCount_-- <= 0) { physicsStep(); subCount_ = SUBDIV - 1; }

        float L = 0.f, R = 0.f;
        for (Voice& vc : voices_) {
            if (vc.id < 0) continue;
            if (vc.held) vc.env += atkCoef_ * (1.f - vc.env);
            else {
                vc.env *= relMul_;
                if (vc.env < 1e-4f) { vc.id = -1; continue; }
            }
            vc.freq += glideCoef_ * (vc.targetFreq - vc.freq);
            double incA = (double)vc.freq * N / sr_;
            vc.phaseA += incA;                if (vc.phaseA >= N) vc.phaseA -= N;
            vc.phaseB += incA * (1.0 + vc.detune); if (vc.phaseB >= N) vc.phaseB -= N;
            float s = 0.5f * (scanWrap(vc.phaseA) + scanWrap(vc.phaseB)) * vc.env * 0.75f;
            L += s * (1.f - vc.pan);
            R += s * vc.pan;
        }

        master_ += (1.f - master_) * 0.0005f;
        // DC block (a static bump is one-signed) then gentle soft clip
        float yl = L - dcxL_ + 0.995f * dcyL_; dcxL_ = L; dcyL_ = yl;
        float yr = R - dcxR_ + 0.995f * dcyR_; dcxR_ = R; dcyR_ = yr;
        out[2*n]     = std::tanh(yl) * 0.9f * master_;
        out[2*n + 1] = std::tanh(yr) * 0.9f * master_;
    }

    // publish the string shape for the LED strip (waves are visible!)
    for (int l = 0; l < NLED; ++l) {
        float pos = (float)l * (N - 1) / (NLED - 1);
        int   i   = std::min((int)pos, N - 2);
        float fr  = pos - i;
        float val = std::fabs(u_[i] * (1.f - fr) + u_[i + 1] * fr);
        led_[l].store(std::min(1.f, val * 1.5f), std::memory_order_relaxed);
    }
}
