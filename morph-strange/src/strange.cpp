#include "strange.h"
#include <algorithm>
#include <cmath>

// The standard Lorenz system orbits its lobes at roughly 1.35 cycles per unit
// time, so a per-sample step of h = f / (1.35 * sr) puts the dominant spectral
// peak near f. Steps above ~6e-3 get subdivided to keep RK2 well-behaved.
static constexpr double SIGMA = 10.0, BETA = 8.0 / 3.0;
static constexpr float  CYCLES_PER_UNIT = 1.35f;
static constexpr double MAX_SUBSTEP    = 0.006;

static inline float frand(uint32_t& s) {          // xorshift, ±1
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (float)(int32_t)s * 4.6566129e-10f;
}

static inline void lorenz(double x, double y, double z, double rho,
                          double& dx, double& dy, double& dz) {
    dx = SIGMA * (y - x);
    dy = x * (rho - z) - y;
    dz = x * y - BETA * z;
}

Strange::Strange(int sampleRate) : sr_(sampleRate) {
    atkCoef_ = 1.f - std::exp(-1.f / (0.003f * sr_));   // 3 ms attack
    relMul_  = std::exp(-1.f / (0.6f * sr_));           // 600 ms release
    slew_    = 1.f - std::exp(-1.f / (0.03f * sr_));    // control smoothing
    for (auto& l : led_) l.store(0.f, std::memory_order_relaxed);
}

void Strange::syncOscs() {
    bool claimed[MAX_TOUCH] = {};
    int  nHeld = 0;
    for (int si = 0; si < MAX_TOUCH; ++si) {
        int cid = slots_[si].id.load(std::memory_order_acquire);
        if (cid < 0) continue;
        int at = -1, spare = -1; float spareEnv = 1e9f;
        for (int oi = 0; oi < MAX_TOUCH; ++oi) {
            if (osc_[oi].id == cid) { at = oi; break; }
            if (!claimed[oi] && !osc_[oi].held && osc_[oi].env < spareEnv) {
                spare = oi; spareEnv = osc_[oi].env;
            }
        }
        if (at < 0) at = spare;
        if (at < 0) continue;
        claimed[at] = true;
        Osc& o = osc_[at];

        float x = slots_[si].x.load(std::memory_order_relaxed);
        float y = slots_[si].y.load(std::memory_order_relaxed);
        float f = slots_[si].force.load(std::memory_order_relaxed);
        float a = slots_[si].area.load(std::memory_order_relaxed);
        float t = slots_[si].orient.load(std::memory_order_relaxed);

        if (o.id != cid || o.env < 1e-4f) {              // fresh voice: kick it
            o.x = 1.0 + frand(rng_); o.y = 8.0 * frand(rng_); o.z = 25.0;
            o.spinPhase = 0.f;
            o.svfLp = o.svfBp = 0.f;
        }
        o.id = cid;
        o.held = true;
        ++nHeld;
        o.targetF    = 40.f * std::pow(2.f, (1.f - y) * 4.9f);   // 40 Hz .. ~1.2 kHz
        o.targetRho  = 20.f + 36.f * x;    // left: dying spirals, right: deep chaos
        o.targetCpl  = f * 8.f;            // press hard, the swarm synchronizes
        o.targetTone = 1.f - a;            // fingertip = tonal, flat press = raw noise
        o.targetPan  = x;
        o.spinRate   = (t - 0.5f) * 12.f;  // twist to spin the sound, ±6 Hz
        o.padX       = x;
    }
    for (int oi = 0; oi < MAX_TOUCH; ++oi)
        if (!claimed[oi]) osc_[oi].held = false;
    gainNorm_ = 0.5f / std::sqrt((float)std::max(1, nHeld));
}

void Strange::render(float* out, uint32_t frames) {
    syncOscs();

    for (uint32_t n = 0; n < frames; ++n) {
        // env-weighted mean field from the previous sample
        float msum = 0.f, wsum = 0.f;
        for (Osc& o : osc_) {
            if (o.id < 0) continue;
            msum += o.lastOut * o.env;
            wsum += o.env;
        }
        const float mean = (wsum > 1e-4f) ? msum / wsum : 0.f;

        float L = 0.f, R = 0.f;
        for (Osc& o : osc_) {
            if (o.id < 0) continue;
            if (o.held) o.env += atkCoef_ * (1.f - o.env);
            else {
                o.env *= relMul_;
                if (o.env < 1e-4f) { o.id = -1; o.lastOut = 0.f; continue; }
            }
            o.f    += slew_ * (o.targetF    - o.f);
            o.rho  += slew_ * (o.targetRho  - o.rho);
            o.cpl  += slew_ * (o.targetCpl  - o.cpl);
            o.tone += slew_ * (o.targetTone - o.tone);
            o.pan  += slew_ * (o.targetPan  - o.pan);

            // integrate the attractor (RK2 midpoint, subdivided at high pitch)
            double h = (double)o.f / (CYCLES_PER_UNIT * sr_);
            int nsub = 1 + (int)(h / MAX_SUBSTEP);
            double hs = h / nsub;
            for (int s = 0; s < nsub; ++s) {
                double d1x, d1y, d1z, d2x, d2y, d2z;
                lorenz(o.x, o.y, o.z, o.rho, d1x, d1y, d1z);
                lorenz(o.x + 0.5 * hs * d1x, o.y + 0.5 * hs * d1y,
                       o.z + 0.5 * hs * d1z, o.rho, d2x, d2y, d2z);
                o.x += hs * d2x; o.y += hs * d2y; o.z += hs * d2z;
            }
            // mean-field coupling + a whisper of noise so calm oscillators
            // can reignite when dragged back into chaotic territory
            o.x += h * o.cpl * ((double)mean * 20.0 - o.x) + 1e-4 * frand(rng_);
            if (!std::isfinite(o.x) || std::fabs(o.x) > 1e3) {
                o.x = 1.0; o.y = 1.0; o.z = o.rho;       // rare blow-up: reseed
            }

            float xs = (float)(o.x * 0.05);              // ±20 -> ~±1
            // tracking bandpass at the oscillator's own pitch
            float fc = 2.f * std::sin((float)M_PI * o.f / sr_);
            o.svfLp += fc * o.svfBp;
            float hp = xs - o.svfLp - 0.4f * o.svfBp;
            o.svfBp += fc * hp;
            float sig = xs + o.tone * (2.0f * o.svfBp - xs);   // raw <-> tonal
            o.lastOut = xs;

            o.spinPhase += 2.f * (float)M_PI * o.spinRate / sr_;
            if (o.spinPhase >  (float)M_PI) o.spinPhase -= 2.f * (float)M_PI;
            if (o.spinPhase < -(float)M_PI) o.spinPhase += 2.f * (float)M_PI;
            float pan = clamp01(o.pan + 0.35f * std::sin(o.spinPhase));

            float s = sig * o.env * gainNorm_;
            L += s * std::cos(pan * 1.5707963f);
            R += s * std::sin(pan * 1.5707963f);
            o.ledAbs += 0.008f * (std::fabs(sig * o.env) - o.ledAbs);
        }

        master_ += (1.f - master_) * 0.0005f;
        float yl = L - dcxL_ + 0.995f * dcyL_; dcxL_ = L; dcyL_ = yl;
        float yr = R - dcxR_ + 0.995f * dcyR_; dcxR_ = R; dcyR_ = yr;
        out[2*n]     = std::tanh(yl) * 0.9f * master_;
        out[2*n + 1] = std::tanh(yr) * 0.9f * master_;
    }

    // LED image: one flickering ember per oscillator at its pad x
    float img[NLED] = {};
    for (const Osc& o : osc_) {
        if (o.id < 0) continue;
        float pos = o.padX * (NLED - 1);
        int   i   = (int)pos;
        float br  = std::min(1.f, o.ledAbs * 2.5f);
        img[i] = std::max(img[i], br);
        if (i > 0)        img[i - 1] = std::max(img[i - 1], br * 0.4f);
        if (i < NLED - 1) img[i + 1] = std::max(img[i + 1], br * 0.4f);
    }
    for (int i = 0; i < NLED; ++i) led_[i].store(img[i], std::memory_order_relaxed);
}
