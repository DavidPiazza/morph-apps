#include "hydra.h"
#include <algorithm>
#include <cmath>

// All twelve heads are harmonics of one 55 Hz fundamental, so self-oscillation
// converges on one enormous virtual string; bending a head glisses between
// overtones of the drone rather than between chord tones.
static constexpr float FUNDAMENTAL_HZ = 55.f;   // A1

// Loop gain is normalized per head (g^(period_h/period_0)) so every harmonic
// shares one decay time — taps bloom and die together instead of bass-only.
static constexpr float G_BASE   = 0.95f;   // idle: strikes ring ~2 s at any pitch
static constexpr float G_BOOST  = 0.30f;   // full force -> 1.25, deep past unity
static constexpr float XMOD_SAMPLES = 26.f; // cross-mod depth at full twist
// Wavefolder morph target: sin(FOLD_K x) folds past |x| ~ pi/(2 FOLD_K); the
// 1.4/FOLD_K makeup keeps the fold branch loud enough to scream, not whimper.
static constexpr float FOLD_K = 2.2f;
static constexpr float FOLD_MAKEUP = 1.4f / FOLD_K;

static inline float frand(uint32_t& s) {          // xorshift, ±1
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    return (float)(int32_t)s * 4.6566129e-10f;
}
static inline float c01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

Hydra::Hydra(int sampleRate) : sr_(sampleRate) {
    for (int h = 0; h < NHEAD; ++h) {
        Head& hd = heads_[h];
        hd.buf.assign(BUFLEN, 0.f);
        hd.basePeriod = (float)sr_ / (FUNDAMENTAL_HZ * (h + 1));
        hd.gRatio = 1.f / (float)(h + 1);
        hd.delay = hd.basePeriod;
        hd.outGain = 1.f / (1.f + 0.06f * h);     // tuck the top of the series
        led_[h].store(0.f, std::memory_order_relaxed);
    }
    for (int i = 0; i < HMAX_TOUCH; ++i) fingers_[i].rng = 0x9E3779B9u * (i + 1);
    gSlew_       = 1.f - std::exp(-1.f / (0.06f * sr_));   // force -> fire, ~60 ms
    dSlew_       = 1.f - std::exp(-1.f / (0.07f * sr_));   // pitch glide, ~70 ms
    eCoef_       = 1.f - std::exp(-1.f / (0.03f * sr_));   // energy follower
    duckAtkCoef_ = 1.f - std::exp(-1.f / (0.05f * sr_));   // eruption cutoff
    duckRelCoef_ = 1.f - std::exp(-1.f / (0.8f  * sr_));   // recovery (force speeds it)
    chargeCoef_  = 1.f / (0.5f * sr_);                     // ~0.5 s of roar fills the lungs
    drainCoef_   = 1.f / (1.6f * sr_);
    burstMul_    = std::exp(-1.f / (0.012f * sr_));        // 12 ms sparkle
}

void Hydra::updateControls() {
    float totRaw = 0.f, ySum = 0.f, twist = 0.f;
    int   nHeld = 0;
    bool  grabbed[NHEAD] = {};

    for (int i = 0; i < HMAX_TOUCH; ++i) {
        Finger& fg = fingers_[i];
        if (slots_[i].id.load(std::memory_order_acquire) < 0) {
            fg.breathGain += 0.3f * (0.f - fg.breathGain);
            fg.bowGain    += 0.3f * (0.f - fg.bowGain);
            continue;
        }
        float x = slots_[i].x.load(std::memory_order_relaxed);
        float y = slots_[i].y.load(std::memory_order_relaxed);
        float f = slots_[i].force.load(std::memory_order_relaxed);
        float o = slots_[i].orient.load(std::memory_order_relaxed);
        float v = slots_[i].vel.load(std::memory_order_relaxed);
        totRaw += f; ySum += y; ++nHeld;
        twist = std::max(twist, std::fabs(o - 0.5f) * 2.f);

        fg.linePos = x * (NHEAD - 1);
        int h = std::min(NHEAD - 1, std::max(0, (int)std::lround(fg.linePos)));
        grabbed[h] = true;
        heads_[h].pitchTarget = std::pow(2.f, (0.5f - y) * 2.f);   // ±1 octave

        // breath: pressure noise, colour follows height on the pad
        float cutoff = 180.f * std::pow(2.f, (1.f - y) * 4.4f);
        fg.breathFc    = 2.f * std::sin((float)M_PI * cutoff / sr_);
        fg.breathGain += 0.3f * (f * f * 0.5f - fg.breathGain);

        // bow: rub velocity excites the grabbed head near its 2nd partial
        float headHz = (float)sr_ * heads_[h].pitchMult / heads_[h].basePeriod;
        float bowHz  = std::min(5000.f, headHz * 2.f);
        fg.bowFc     = 2.f * std::sin((float)M_PI * bowHz / sr_);
        fg.bowGain  += 0.3f * (v * std::sqrt(f) * 1.2f - fg.bowGain);

        // tap: a raised-cosine pluck one head-period long (a white burst has
        // almost no energy at the fundamental; a shaped bump rings for seconds)
        float st = slots_[i].strike.exchange(0.f, std::memory_order_relaxed);
        if (st > 0.f) {
            fg.pulseAmp   = st;
            fg.pulsePhase = 0.f;
            fg.pulseInc   = heads_[h].pitchMult / heads_[h].basePeriod;
            fg.burstEnv   = std::min(1.f, fg.burstEnv + 0.4f * st);
        }
    }

    // released heads regrow toward their harmonic slowly; grabs move faster
    for (int h = 0; h < NHEAD; ++h) {
        if (!grabbed[h]) heads_[h].pitchTarget = 1.f;
        float slew = grabbed[h] ? 0.20f : 0.03f;
        heads_[h].pitchMult += slew * (heads_[h].pitchTarget - heads_[h].pitchMult);
    }

    float tot01 = std::min(1.f, totRaw);
    gTarget_    = G_BASE + G_BOOST * tot01;
    // crushing pressure (well past the gain ceiling) folds the saturator
    foldTarget_ = c01((totRaw - 1.15f) * 1.2f);
    xmodTarget_ = twist * twist;
    // harder press -> the lungs drain and recover faster -> angrier eruptions
    anyHeld_ = nHeld > 0;
    if (anyHeld_) {
        drainCoef_   = 1.f / ((1.6f - 1.1f * tot01) * sr_);
        duckRelCoef_ = 1.f - std::exp(-1.f / ((0.7f - 0.5f * tot01) * sr_));
    } else {
        // all fingers lifted: the lungs let go so release tails ring freely
        choking_ = false;
        fatigue_ = std::max(0.f, fatigue_ - 0.05f);
        drainCoef_   = 1.f / (0.5f * sr_);
        duckRelCoef_ = 1.f - std::exp(-1.f / (0.25f * sr_));
    }
    // ...and the duck gets shallower, so heavy force stays past unity even
    // fully ducked: moderate pressure breathes, a hard lean howls without pause
    duckMax_ = 0.30f - 0.18f * tot01;

    float bright = nHeld ? 1.f - ySum / nHeld : 0.35f;
    dampTarget_ = 0.06f + 0.55f * bright;
    damp_ += 0.2f * (dampTarget_ - damp_);
}

void Hydra::render(float* out, uint32_t frames) {
    updateControls();

    for (uint32_t n = 0; n < frames; ++n) {
        g_    += gSlew_ * (gTarget_ - g_);
        fold_ += 0.001f * (foldTarget_ - fold_);
        xmod_ += 0.001f * (xmodTarget_ - xmod_);

        // excitation: strikes, bows and breath from every finger
        float excIn[NHEAD] = {};
        for (Finger& fg : fingers_) {
            float s = 0.f;
            if (fg.pulseAmp > 0.f) {                       // mallet pluck
                s += fg.pulseAmp * 0.5f * (1.f - std::cos(2.f * (float)M_PI * fg.pulsePhase));
                fg.pulsePhase += fg.pulseInc;
                if (fg.pulsePhase >= 1.f) fg.pulseAmp = 0.f;
            }
            if (fg.burstEnv > 1e-5f) {                     // mallet sparkle
                s += frand(fg.rng) * fg.burstEnv;
                fg.burstEnv *= burstMul_;
            }
            if (fg.breathGain > 1e-5f) {                   // pressure noise
                float w = frand(fg.rng);
                fg.breathLp += fg.breathFc * fg.breathBp;
                float hp = w - fg.breathLp - 0.7f * fg.breathBp;
                fg.breathBp += fg.breathFc * hp;
                s += fg.breathBp * fg.breathGain;
            }
            if (fg.bowGain > 1e-5f) {                      // rosin
                float w = frand(fg.rng);
                fg.bowLp += fg.bowFc * fg.bowBp;
                float hp = w - fg.bowLp - 0.4f * fg.bowBp;
                fg.bowBp += fg.bowFc * hp;
                s += fg.bowBp * fg.bowGain;
            }
            if (s == 0.f) continue;
            int   l0 = (int)fg.linePos;
            float fr = fg.linePos - l0;
            int   l1 = std::min(l0 + 1, NHEAD - 1);
            excIn[l0] += s * (1.f - fr);
            excIn[l1] += s * fr;
        }

        // read all heads; each head's delay is cross-modulated at audio rate
        // by its neighbour's previous output (chorus -> FM chaos with twist)
        float rd[NHEAD], sum = 0.f, absAcc = 0.f;
        for (int h = 0; h < NHEAD; ++h) {
            Head& hd = heads_[h];
            float target = hd.basePeriod / hd.pitchMult;
            hd.delay += dSlew_ * (target - hd.delay);
            float mod = xmod_ * XMOD_SAMPLES * heads_[(h + NHEAD - 1) % NHEAD].lastRd;
            float d   = std::min((float)BUFLEN - 4.f, std::max(4.f, hd.delay + mod));
            float rpos = (float)hd.w - d;
            int   ri   = (int)std::floor(rpos);
            float rf   = rpos - ri;
            float a = hd.buf[ri & MASK], b = hd.buf[(ri + 1) & MASK];
            rd[h] = a + rf * (b - a);
            sum    += rd[h];
            absAcc += std::fabs(rd[h]);
        }

        // the hydra's lungs: fatigue charges while the network roars under a
        // finger, chokes the loop when full, then drains through a pause and
        // releases — a guaranteed limit cycle whatever level the saturator
        // settles at. Heavy force shrinks the duck until the loop stays past
        // unity and the howl sustains (with a pumping edge).
        energy_ += eCoef_ * (absAcc / NHEAD - energy_);
        if (!choking_ && anyHeld_)
            fatigue_ += chargeCoef_ * c01(energy_ * 12.f);
        fatigue_ = c01(fatigue_ - drainCoef_);
        if (fatigue_ >= 1.f) choking_ = true;
        else if (fatigue_ <= 0.25f) choking_ = false;
        float duckTarget = choking_ ? duckMax_ : 0.f;
        duck_ += (duckTarget > duck_ ? duckAtkCoef_ : duckRelCoef_) * (duckTarget - duck_);
        float gEffBase = g_ * (1.f - duck_);

        // Householder feedback, damped, then the MORPHING saturator: tanh at
        // rest, folding past |x|~0.7 as fold_ rises under crushing pressure.
        // Gain is normalized per head so all harmonics decay/bloom together.
        const float hmix = 2.f / NHEAD;
        for (int h = 0; h < NHEAD; ++h) {
            Head& hd = heads_[h];
            hd.lastRd = rd[h];
            float fb = std::pow(gEffBase, hd.gRatio) * (rd[h] - hmix * sum);
            hd.lp += damp_ * (fb - hd.lp);
            float x = excIn[h] + hd.lp;
            float shaped = (1.f - fold_) * std::tanh(x)
                         + fold_ * std::sin(FOLD_K * x) * FOLD_MAKEUP;
            float y = shaped - hd.dcx + 0.995f * hd.dcy;
            hd.dcx = shaped; hd.dcy = y;
            hd.buf[hd.w] = y;
            hd.w = (hd.w + 1) & MASK;
            hd.env += 0.0015f * (std::fabs(rd[h]) - hd.env);
        }

        master_ += (1.f - master_) * 0.0005f;
        float L = 0.f, R = 0.f;
        for (int h = 0; h < NHEAD; ++h) {
            float s = rd[h] * heads_[h].outGain * 0.22f;
            if (h & 1) R += s; else L += s;
        }
        float yl = L - dcxL_ + 0.995f * dcyL_; dcxL_ = L; dcyL_ = yl;
        float yr = R - dcxR_ + 0.995f * dcyR_; dcxR_ = R; dcyR_ = yr;
        out[2*n]     = std::tanh(yl) * 0.9f * master_;
        out[2*n + 1] = std::tanh(yr) * 0.9f * master_;
    }

    for (int h = 0; h < NHEAD; ++h)
        led_[h].store(std::min(1.f, heads_[h].env * 2.5f), std::memory_order_relaxed);
    breathOut_.store(duckMax_ > 0.f ? duck_ / duckMax_ : 0.f, std::memory_order_relaxed);
    energyOut_.store(energy_, std::memory_order_relaxed);
}
