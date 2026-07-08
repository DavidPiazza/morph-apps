#include "cauldron.h"
#include <algorithm>
#include <cmath>

// Chord tuning of the 8 lines: A + fifths/thirds stack (A1 E2 A2 C#3 E3 G3 B3
// D4). Feedback combs at these delays resonate at these pitches, so when the
// loop gain crosses unity the cauldron sings an A9 chord.
static constexpr float TUNING_HZ[Cauldron::NLINE] = {
    55.f, 82.407f, 110.f, 138.591f, 164.814f, 195.998f, 246.942f, 293.665f
};

static constexpr float G_BASE  = 0.92f;   // idle loop gain: ~seconds of ring
static constexpr float G_BOOST = 0.27f;   // full-force gain = 1.19 -> self-osc

static inline float frand(uint32_t& s) {          // xorshift, ±1
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (float)(int32_t)s * 4.6566129e-10f;
}

Cauldron::Cauldron(int sampleRate) : sr_(sampleRate) {
    for (int l = 0; l < NLINE; ++l) {
        Line& ln = lines_[l];
        ln.buf.assign(BUFLEN, 0.f);
        ln.basePeriod = (float)sr_ / TUNING_HZ[l];
        ln.delay = ln.basePeriod;
        ln.lfoInc = 2.f * (float)M_PI * (4.3f + 0.37f * l) / sr_;  // ~4-7 Hz warble
        ln.lfoPhase = 0.7f * l;
        led_[l].store(0.f, std::memory_order_relaxed);
    }
    for (int i = 0; i < MAX_TOUCH; ++i) exc_[i].rng = 0x9E3779B9u * (i + 1);
    gSlew_     = 1.f - std::exp(-1.f / (0.06f * sr_));   // force -> heat, ~60 ms
    dSlew_     = 1.f - std::exp(-1.f / (0.07f * sr_));   // delay glide, ~70 ms Doppler
    pitchSlew_ = 0.15f;                                  // block rate
}

void Cauldron::updateControls() {
    float totForce = 0.f, ySum = 0.f;
    int   nHeld = 0;
    bool  grabbed[NLINE] = {};

    for (int i = 0; i < MAX_TOUCH; ++i) {
        Exciter& e = exc_[i];
        if (slots_[i].id.load(std::memory_order_acquire) < 0) {
            e.gain += 0.3f * (0.f - e.gain);            // fade the breath out
            continue;
        }
        float x = slots_[i].x.load(std::memory_order_relaxed);
        float y = slots_[i].y.load(std::memory_order_relaxed);
        float f = slots_[i].force.load(std::memory_order_relaxed);
        float o = slots_[i].orient.load(std::memory_order_relaxed);
        totForce += f; ySum += y; ++nHeld;

        // breath: filtered noise, brighter toward the top of the pad
        float cutoff = 200.f * std::pow(2.f, (1.f - y) * 4.3f);   // 200 Hz .. ~4 kHz
        e.fc      = 2.f * std::sin((float)M_PI * cutoff / sr_);
        e.gain   += 0.3f * (f * f * 0.55f - e.gain);
        e.linePos = x * (NLINE - 1);

        // grab the nearest line: y bends its pitch ±1 octave, twist warbles it
        int l = std::min(NLINE - 1, std::max(0, (int)std::lround(e.linePos)));
        grabbed[l] = true;
        lines_[l].pitchTarget = std::pow(2.f, (0.5f - y) * 2.f);
        lines_[l].wobTarget   = std::fabs(o - 0.5f) * 2.f * 0.02f;   // up to ±2%
    }

    for (int l = 0; l < NLINE; ++l) {
        if (!grabbed[l]) { lines_[l].pitchTarget = 1.f; lines_[l].wobTarget = 0.f; }
        lines_[l].pitchMult += pitchSlew_ * (lines_[l].pitchTarget - lines_[l].pitchMult);
        lines_[l].wobDepth  += pitchSlew_ * (lines_[l].wobTarget   - lines_[l].wobDepth);
    }

    // total force is the fire under the cauldron: past ~unity it self-oscillates
    gTarget_ = G_BASE + G_BOOST * std::min(1.f, totForce);
    // fingers high on the pad = bright/screamy loop, low = dark rumble
    float bright = nHeld ? 1.f - ySum / nHeld : 0.35f;
    dampTarget_ = 0.06f + 0.55f * bright;
    damp_ += 0.2f * (dampTarget_ - damp_);
}

void Cauldron::render(float* out, uint32_t frames) {
    updateControls();

    for (uint32_t n = 0; n < frames; ++n) {
        g_ += gSlew_ * (gTarget_ - g_);

        // per-finger breath into the network
        float excIn[NLINE] = {};
        for (Exciter& e : exc_) {
            if (e.gain < 1e-5f) continue;
            float w = frand(e.rng);
            e.svfLp += e.fc * e.svfBp;
            float hp = w - e.svfLp - 0.7f * e.svfBp;
            e.svfBp += e.fc * hp;
            float s = e.svfBp * e.gain;
            int   l0 = (int)e.linePos;
            float fr = e.linePos - l0;
            int   l1 = std::min(l0 + 1, NLINE - 1);
            excIn[l0] += s * (1.f - fr);
            excIn[l1] += s * fr;
        }

        // read all lines (fractional, delay time slewed -> Doppler glisses)
        float rd[NLINE], sum = 0.f;
        for (int l = 0; l < NLINE; ++l) {
            Line& ln = lines_[l];
            ln.lfoPhase += ln.lfoInc;
            if (ln.lfoPhase > 2.f * (float)M_PI) ln.lfoPhase -= 2.f * (float)M_PI;
            float target = ln.basePeriod / ln.pitchMult
                         * (1.f + ln.wobDepth * std::sin(ln.lfoPhase));
            ln.delay += dSlew_ * (target - ln.delay);

            float rpos = (float)ln.w - ln.delay;
            int   ri   = (int)std::floor(rpos);
            float rf   = rpos - ri;
            float a = ln.buf[ri & MASK], b = ln.buf[(ri + 1) & MASK];
            rd[l] = a + rf * (b - a);
            sum  += rd[l];
        }

        // Householder feedback (energy preserving), damped + saturated in-loop
        for (int l = 0; l < NLINE; ++l) {
            Line& ln = lines_[l];
            float fb = g_ * (rd[l] - 0.25f * sum);
            ln.lp += damp_ * (fb - ln.lp);              // HF damping
            float x = std::tanh(excIn[l] + ln.lp);      // the walls of the pot
            float y = x - ln.dcx + 0.995f * ln.dcy;     // DC can't build up
            ln.dcx = x; ln.dcy = y;
            ln.buf[ln.w] = y;
            ln.w = (ln.w + 1) & MASK;
            ln.env += 0.0015f * (std::fabs(rd[l]) - ln.env);
        }

        master_ += (1.f - master_) * 0.0005f;
        float L = 0.30f * (rd[0] + rd[2] + rd[4] + rd[6]);
        float R = 0.30f * (rd[1] + rd[3] + rd[5] + rd[7]);
        float yl = L - dcxL_ + 0.995f * dcyL_; dcxL_ = L; dcyL_ = yl;
        float yr = R - dcxR_ + 0.995f * dcyR_; dcxR_ = R; dcyR_ = yr;
        out[2*n]     = std::tanh(yl) * 0.9f * master_;
        out[2*n + 1] = std::tanh(yr) * 0.9f * master_;
    }

    for (int l = 0; l < NLINE; ++l)
        led_[l].store(std::min(1.f, lines_[l].env * 2.5f), std::memory_order_relaxed);
}
