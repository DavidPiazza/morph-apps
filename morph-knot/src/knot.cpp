#include "knot.h"
#include <algorithm>
#include <cmath>

static constexpr float PI = 3.14159265358979323846f;
static constexpr int PERM_A[Knot::NNODE] = { 0, 5, 11, 2, 14, 7, 9, 1, 12, 4, 15, 6, 10, 3, 13, 8 };
static constexpr int PERM_B[Knot::NNODE] = { 9, 2, 13, 6, 15, 0, 11, 4, 1, 10, 5, 14, 7, 12, 3, 8 };

struct Cx {
    float r, i;
};

static inline float c01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

static inline float wrapDistance(float a, float b) {
    float d = std::fabs(a - b);
    return std::min(d, (float)Knot::NNODE - d);
}

static inline Cx cmul(Cx a, Cx b) {
    return { a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r };
}

static inline Cx cadd(Cx a, Cx b) {
    return { a.r + b.r, a.i + b.i };
}

static inline Cx cscale(Cx a, float s) {
    return { a.r * s, a.i * s };
}

static inline Cx cinv(Cx z) {
    float d = std::max(0.08f, z.r * z.r + z.i * z.i);
    return { z.r / d, -z.i / d };
}

Knot::Knot(int sampleRate) : sr_(sampleRate) {
    // Prime-ish millisecond spacings: close enough to ring, crooked enough to
    // avoid a polite chord when the graph is idle.
    static constexpr float BASE_MS[NNODE] = {
        11.f, 13.f, 17.f, 19.f, 23.f, 29.f, 31.f, 37.f,
        41.f, 43.f, 47.f, 53.f, 59.f, 61.f, 67.f, 71.f
    };
    static constexpr float RES_HZ[NNODE] = {
        55.0f, 73.416f, 82.407f, 110.0f, 146.832f, 164.814f, 220.0f, 293.665f,
        329.628f, 440.0f, 587.330f, 659.255f, 880.0f, 1174.660f, 1318.510f, 1760.0f
    };
    for (int i = 0; i < NNODE; ++i) {
        Node& n = nodes_[i];
        n.buf.assign(BUFLEN, 0.f);
        n.baseDelay = BASE_MS[i] * 0.001f * sr_;
        n.delay = n.delayTarget = n.baseDelay;
        n.resHzBase = RES_HZ[i];
        n.resFc = n.resFcTarget = 2.f * std::sin(PI * std::min(0.18f * sr_, RES_HZ[i]) / sr_);
        n.modPhase = 0.41f * i;
        n.modInc = 2.f * PI * (0.05f + 0.013f * i) / sr_;
    }
    for (int i = 0; i < MAX_TOUCH; ++i) {
        pulses_[i].phase = 0.071f * i;
        pulses_[i].inc = pulses_[i].incTarget = 6.f / sr_;
    }
    for (auto& l : led_) l.store(0.f, std::memory_order_relaxed);

    gSlew_     = 1.f - std::exp(-1.f / (0.055f * sr_));
    delaySlew_ = 1.f - std::exp(-1.f / (0.080f * sr_));
    slowSlew_  = 1.f - std::exp(-1.f / (0.030f * sr_));
}

void Knot::updateControls() {
    float delayAcc[NNODE], resAcc[NNODE], weightAcc[NNODE], pull[NNODE];
    for (int i = 0; i < NNODE; ++i) {
        delayAcc[i] = nodes_[i].baseDelay * 0.08f;   // weak gravity to the idle graph
        resAcc[i] = nodes_[i].resHzBase * 0.08f;
        weightAcc[i] = 0.08f;
        pull[i] = 0.f;
    }

    float totalForce = 0.f, xSum = 0.f, ySum = 0.f, areaSum = 0.f, twist = 0.f;
    int   nHeld = 0;

    for (int i = 0; i < MAX_TOUCH; ++i) {
        PulseTrain& p = pulses_[i];
        int cid = slots_[i].id.load(std::memory_order_acquire);
        if (cid < 0) {
            p.held = false;
            p.ampTarget = 0.f;
            p.amp += 0.18f * (p.ampTarget - p.amp);
            if (p.amp < 1e-4f) p.id = -1;
            continue;
        }

        float x = slots_[i].x.load(std::memory_order_relaxed);
        float y = slots_[i].y.load(std::memory_order_relaxed);
        float f = slots_[i].force.load(std::memory_order_relaxed);
        float a = slots_[i].area.load(std::memory_order_relaxed);
        float o = slots_[i].orient.load(std::memory_order_relaxed);

        if (p.id != cid) {
            p.id = cid;
            p.phase = 0.f;                         // every finger begins with a click-train onset
        }
        p.held = true;
        ++nHeld;
        totalForce += f;
        xSum += x;
        ySum += y;
        areaSum += a;
        twist = std::max(twist, std::fabs(o - 0.5f) * 2.f);

        p.pos = x * (NNODE - 1);
        p.spread = 0.25f + 4.7f * a;
        p.ampTarget = 0.86f * f * f * (0.45f + 0.55f * f);
        p.skewTarget = (o - 0.5f) * 2.f;

        // Pulse-train rate: bottom is sparse trigger language, top becomes
        // audio-rate teeth. X nudges the rate so identical heights still beat.
        float rate = 2.5f * std::pow(2.f, (1.f - y) * 8.35f + 0.55f * x);
        p.incTarget = std::min(0.45f, rate / sr_);
        p.widthTarget = 0.010f + 0.17f * a + 0.035f * twist;
        p.amp   += 0.24f * (p.ampTarget   - p.amp);
        p.inc   += 0.20f * (p.incTarget   - p.inc);
        p.width += 0.16f * (p.widthTarget - p.width);
        p.skew  += 0.18f * (p.skewTarget  - p.skew);

        // Finger position pulls nearby delay lines into a new memory length.
        float minDelay = 8.f + 42.f * x;
        float maxDelay = 0.74f * sr_;
        float desired = minDelay * std::pow(maxDelay / minDelay, y * y);
        float resHz = 42.f * std::pow(2.f, (1.f - y) * 6.6f + 0.45f * x);
        resHz = std::min(0.18f * sr_, std::max(36.f, resHz));
        float radius = 0.45f + 5.2f * a;
        for (int n = 0; n < NNODE; ++n) {
            float d = wrapDistance((float)n, p.pos);
            float w = f * std::exp(-(d * d) / (2.f * radius * radius));
            delayAcc[n] += desired * w;
            resAcc[n] += resHz * w;
            weightAcc[n] += w;
            pull[n] = std::max(pull[n], c01(w * 1.8f));
        }
    }

    float total01 = c01(totalForce);
    float heat = c01((totalForce - 0.34f) / 0.74f);
    heat = heat * heat * (3.f - 2.f * heat);          // casual touches stay below unity

    for (int n = 0; n < NNODE; ++n) {
        nodes_[n].delayTarget = delayAcc[n] / weightAcc[n];
        float hz = resAcc[n] / weightAcc[n];
        nodes_[n].resFcTarget = 2.f * std::sin(PI * std::min(0.18f * sr_, hz) / sr_);
        nodes_[n].resAmtTarget = 0.10f + 0.36f * pull[n] + 0.12f * heat;
        nodes_[n].pullTarget = pull[n];
        nodes_[n].pull += 0.22f * (nodes_[n].pullTarget - nodes_[n].pull);
    }

    float xAvg = nHeld ? xSum / nHeld : 0.5f;
    float yAvg = nHeld ? ySum / nHeld : 0.65f;
    float areaAvg = nHeld ? areaSum / nHeld : 0.f;

    gTarget_ = 0.78f + 0.41f * heat;
    colorTarget_ = 0.030f + 0.58f * (1.f - yAvg);
    scatterTarget_ = c01(0.10f + 0.54f * areaAvg + 0.28f * heat);
    tearTarget_ = c01(twist * twist * (0.12f + 0.88f * heat));
    foldTarget_ = c01((totalForce - 1.22f) * 1.05f + 0.12f * twist * heat);
    modDepthTarget_ = 4.f + 34.f * areaAvg + 128.f * tearTarget_ + 60.f * heat * twist;
    funcRateTarget_ = c01(0.08f + 0.50f * heat + 0.30f * twist + 0.20f * areaAvg);

    // Complex modulation coefficients. X/Y set the polynomial angles, force
    // and area set magnitudes, and orientation moves the rational pole.
    float a1 = 0.16f + 0.70f * heat + 0.12f * total01;
    float a2 = 0.06f + 0.62f * twist * (0.35f + 0.65f * heat);
    float a3 = 0.05f + 0.52f * areaAvg;
    float ph1 = 2.f * PI * (xAvg + 0.19f * twist);
    float ph2 = 2.f * PI * (yAvg + 0.31f * areaAvg);
    float ph3 = ph1 - 1.7f * ph2 + PI * total01;
    c1rTarget_ = a1 * std::cos(ph1); c1iTarget_ = a1 * std::sin(ph1);
    c2rTarget_ = a2 * std::cos(ph2); c2iTarget_ = a2 * std::sin(ph2);
    c3rTarget_ = a3 * std::cos(ph3); c3iTarget_ = a3 * std::sin(ph3);

    float poleMag = 0.06f + 0.62f * tearTarget_;
    float polePhase = 2.f * PI * (0.15f + xAvg * 0.53f + yAvg * 0.31f + twist * 0.25f);
    prTarget_ = poleMag * std::cos(polePhase);
    piTarget_ = poleMag * std::sin(polePhase);
}

void Knot::render(float* out, uint32_t frames) {
    updateControls();

    for (uint32_t frame = 0; frame < frames; ++frame) {
        g_        += gSlew_    * (gTarget_        - g_);
        color_    += slowSlew_ * (colorTarget_    - color_);
        scatter_  += slowSlew_ * (scatterTarget_  - scatter_);
        tear_     += slowSlew_ * (tearTarget_     - tear_);
        fold_     += slowSlew_ * (foldTarget_     - fold_);
        modDepth_ += slowSlew_ * (modDepthTarget_ - modDepth_);
        funcRate_ += slowSlew_ * (funcRateTarget_ - funcRate_);
        c1r_ += slowSlew_ * (c1rTarget_ - c1r_); c1i_ += slowSlew_ * (c1iTarget_ - c1i_);
        c2r_ += slowSlew_ * (c2rTarget_ - c2r_); c2i_ += slowSlew_ * (c2iTarget_ - c2i_);
        c3r_ += slowSlew_ * (c3rTarget_ - c3r_); c3i_ += slowSlew_ * (c3iTarget_ - c3i_);
        pr_  += slowSlew_ * (prTarget_  - pr_);  pi_  += slowSlew_ * (piTarget_  - pi_);

        float excIn[NNODE] = {};
        for (PulseTrain& p : pulses_) {
            if (p.amp < 1e-5f && !p.held) continue;
            float prev = p.phase;
            p.phase += p.inc;
            bool wrapped = p.phase >= 1.f;
            if (wrapped) p.phase -= std::floor(p.phase);

            float width = std::min(0.45f, std::max(0.004f, p.width));
            if (p.phase >= width && !wrapped) continue;
            float u = (p.phase < width) ? (p.phase / width)
                                         : std::min(0.95f, 0.25f + 0.5f * prev);
            float window = 0.5f - 0.5f * std::cos(2.f * PI * u);
            float biphasic = std::sin(2.f * PI * u) * window;
            float monopulse = (window - 0.5f) * 0.45f;
            float pulse = (biphasic + p.skew * monopulse) * p.amp;

            for (int n = 0; n < NNODE; ++n) {
                float d = wrapDistance((float)n, p.pos);
                float r = std::max(0.20f, p.spread);
                float gain = std::exp(-(d * d) / (2.f * r * r));
                float polarity = ((n + (p.skew > 0.f ? 1 : 0)) & 1) ? -1.f : 1.f;
                excIn[n] += pulse * gain * (1.f - 0.25f * tear_ * polarity);
            }
        }

        float rd[NNODE], fnRe[NNODE], fnIm[NNODE], sum = 0.f;
        Cx c1{ c1r_, c1i_ }, c2{ c2r_, c2i_ }, c3{ c3r_, c3i_ }, pole{ pr_, pi_ };
        for (int i = 0; i < NNODE; ++i) {
            Node& n = nodes_[i];
            n.modPhase += n.modInc * (0.25f + 3.5f * funcRate_);
            if (n.modPhase > 2.f * PI) n.modPhase -= 2.f * PI;

            float theta = n.modPhase + 0.013f * i + 0.10f * nodes_[(i + 3) & (NNODE - 1)].lastRd;
            Cx z{ std::cos(theta), std::sin(theta) };
            Cx z2 = cmul(z, z);
            Cx z3 = cmul(z2, z);
            Cx poly = cadd(cadd(cmul(c1, z), cmul(c2, z2)), cmul(c3, { z3.r, -z3.i }));
            Cx pz = cmul(pole, z);
            Cx rational = cinv({ 1.f - pz.r, -pz.i });
            Cx fn = cadd(poly, cscale(rational, 0.18f + 0.42f * tear_));
            fnRe[i] = std::tanh(0.80f * fn.r + 0.30f * fn.i);
            fnIm[i] = std::tanh(0.72f * fn.i - 0.26f * fn.r);

            n.delay += delaySlew_ * (n.delayTarget - n.delay);
            float neighbour = nodes_[(i + 5) & (NNODE - 1)].lastRd;
            float phaseWarp = std::sin(2.31f * n.modPhase + 1.4f * fnIm[i] + 0.20f * n.lastRd);
            float slowOrbit = std::cos(0.37f * n.modPhase + 2.0f * fnRe[i]);
            float modalPush = nodes_[(i + 2) & (NNODE - 1)].resBp;
            float mod = modDepth_ * (0.68f * fnRe[i] + 0.30f * fnIm[i] + 0.18f * phaseWarp)
                      + (0.30f + tear_) * 24.f * slowOrbit
                      + tear_ * (46.f * fnIm[i] + 58.f * neighbour)
                      + 10.f * modalPush;
            float d = std::min((float)BUFLEN - 4.f, std::max(4.f, n.delay + mod));
            float rpos = (float)n.w - d;
            int   ri   = (int)std::floor(rpos);
            float rf   = rpos - ri;
            float a = n.buf[ri & MASK], b = n.buf[(ri + 1) & MASK];
            float raw = a + rf * (b - a);
            n.resFc += slowSlew_ * (n.resFcTarget - n.resFc);
            n.resAmt += slowSlew_ * (n.resAmtTarget - n.resAmt);
            n.resLp += n.resFc * n.resBp;
            float damp = 0.22f + 0.55f * (1.f - n.resAmt);
            float hp = raw - n.resLp - damp * n.resBp;
            n.resBp += n.resFc * hp;
            if (!std::isfinite(n.resLp) || !std::isfinite(n.resBp)) {
                n.resLp = 0.f;
                n.resBp = 0.f;
            }
            n.resLp = std::tanh(0.7f * n.resLp) * 1.4f;
            n.resBp = std::tanh(0.7f * n.resBp) * 1.4f;
            float focused = raw * (1.f - 0.22f * n.resAmt) + 1.85f * n.resBp * n.resAmt;
            rd[i] = std::tanh(focused);
            sum += rd[i];
        }
        float mean = sum / NNODE;

        float L = 0.f, R = 0.f;
        int spin = ((int)std::floor((std::fabs(c1r_) + std::fabs(c2i_)) * 11.f)) & (NNODE - 1);
        float feedbackTrim = 0.68f + 0.24f * c01((g_ - 0.86f) / 0.33f);
        for (int i = 0; i < NNODE; ++i) {
            Node& n = nodes_[i];
            float ring = 0.5f * (rd[(i - 1) & (NNODE - 1)] + rd[(i + 1) & (NNODE - 1)]);
            float star = mean - 0.22f * rd[i];
            float mirror = rd[NNODE - 1 - i];
            float worm = 0.58f * rd[PERM_A[(i + spin) & (NNODE - 1)]]
                       - 0.44f * rd[PERM_B[i]]
                       + 0.34f * mirror * (fnIm[i] > 0.f ? 1.f : -1.f);
            float torn = (1.f - tear_) * star + tear_ * worm;
            float routed = (1.f - scatter_) * ring + scatter_ * torn;
            routed *= 0.72f + 0.18f * fnRe[(i + 7) & (NNODE - 1)];

            n.lp += color_ * (g_ * feedbackTrim * routed - n.lp);
            float x = excIn[i] + n.lp;
            float drive = 1.10f + 4.6f * fold_;
            float soft = std::tanh(drive * x) / std::tanh(drive);
            float folded = std::sin((2.3f + 5.1f * fold_) * x) * 0.46f;
            float shaped = (1.f - fold_) * soft + fold_ * folded;
            float y = shaped - n.dcx + 0.995f * n.dcy;
            n.dcx = shaped;
            n.dcy = y;
            n.buf[n.w] = y;
            n.w = (n.w + 1) & MASK;
            n.lastRd = rd[i];
            n.env += 0.0018f * (std::fabs(rd[i]) - n.env);

            float pan = 0.5f + 0.48f * std::sin(2.f * PI * (float)i / NNODE + 0.55f * fnIm[i]);
            float s = rd[i] * 0.15f;
            L += s * std::cos(pan * 1.5707963f);
            R += s * std::sin(pan * 1.5707963f);
        }

        master_ += (1.f - master_) * 0.0005f;
        float yl = L - dcxL_ + 0.995f * dcyL_; dcxL_ = L; dcyL_ = yl;
        float yr = R - dcxR_ + 0.995f * dcyR_; dcxR_ = R; dcyR_ = yr;
        out[2 * frame]     = std::tanh(yl) * 0.88f * master_;
        out[2 * frame + 1] = std::tanh(yr) * 0.88f * master_;
    }

    float img[NLED] = {};
    for (int i = 0; i < NNODE; ++i) {
        float pos = (float)i * (NLED - 1) / (NNODE - 1);
        int   p = (int)pos;
        float fr = pos - p;
        float br = std::min(1.f, nodes_[i].env * 3.2f + nodes_[i].pull * 0.35f);
        img[p] = std::max(img[p], br * (1.f - fr));
        if (p + 1 < NLED) img[p + 1] = std::max(img[p + 1], br * fr);
        if (tear_ > 0.05f) {
            int q = PERM_A[i] * (NLED - 1) / (NNODE - 1);
            img[q] = std::max(img[q], br * tear_ * 0.55f);
        }
    }
    int spark = std::min(NLED - 1, std::max(0, (int)((std::fabs(c1r_) + std::fabs(c2i_)) * 7.f)));
    img[spark] = std::max(img[spark], tear_ * 0.8f);
    for (int i = 0; i < NLED; ++i)
        led_[i].store(std::min(1.f, img[i]), std::memory_order_relaxed);
}
