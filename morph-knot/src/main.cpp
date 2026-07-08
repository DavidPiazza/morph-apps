// morph-knot -- pulse trains into a complex-modulated delay graph.
//
// Sixteen delay nodes are tied into a mutable feedback graph. Each finger
// creates a deterministic pulse train and sends it into nearby delay lines.
// The delay offsets and routing gains are modulated by a complex function
// f(z) = c1 z + c2 z^2 + c3 conj(z)^3 + rational pole; the Morph data moves
// those coefficients in real time. A tuned resonator catches each delay read
// before it re-enters the graph, so the loop feeds into howls before it
// dissolves. No filtered noise: just pulses, feedback, complex modulation,
// resonators, and saturation.
//
//   finger x      -> which graph node you grab / where energy enters
//   finger y      -> pulse-train rate and delay length (top = fast/metallic)
//   force         -> pulse amplitude and feedback heat; firm lean to self-oscillate
//   area          -> pulse width and topology spread
//   orientation   -> complex pole / graph tear / pulse skew
//   LED strip     -> graph energy, touch pull, and torn topology flicker
#include "knot.h"
#include <sensel/morph.h>
#include "touch.h"

#include <miniaudio.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>
#include <vector>

using sensel::Contact;
using sensel::Morph;

static constexpr int SAMPLE_RATE = 48000;

static std::atomic<bool> g_running{true};
static void onSigint(int) { g_running = false; }

static void audioCallback(ma_device* dev, void* out, const void*, ma_uint32 frames) {
    static_cast<Knot*>(dev->pUserData)->render(static_cast<float*>(out), frames);
}

int main() {
    std::signal(SIGINT, onSigint);

    Knot engine(SAMPLE_RATE);

    ma_device_config dc = ma_device_config_init(ma_device_type_playback);
    dc.playback.format   = ma_format_f32;
    dc.playback.channels = 2;
    dc.sampleRate        = SAMPLE_RATE;
    dc.dataCallback      = audioCallback;
    dc.pUserData         = &engine;
    ma_device device;
    if (ma_device_init(nullptr, &dc, &device) != MA_SUCCESS) {
        std::printf("failed to open audio device\n"); return 1;
    }
    ma_device_start(&device);

    Morph morph;
    if (!morph.open()) {
        std::printf("no Sensel Morph found\n");
        ma_device_uninit(&device);
        return 1;
    }
    morph.startContacts();
    std::printf("morph-knot: pulse the graph, twist the coefficients, press until it folds. ctrl-c to quit.\n");

    const float W = morph.widthMm(), H = morph.heightMm();
    const int   nLeds = morph.numLeds();
    std::vector<Contact> contacts;

    while (g_running) {
        int n = morph.poll(contacts);
        if (n >= 0) {
            publishTouches(contacts, engine.touches(), W, H);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        for (int i = 0; i < nLeds; ++i) {
            float pos = (nLeds > 1) ? (float)i * (Knot::NLED - 1) / (nLeds - 1) : 0.f;
            int   a   = std::min((int)pos, Knot::NLED - 2);
            float fr  = pos - a;
            float v   = engine.ledLevel(a) * (1.f - fr) + engine.ledLevel(a + 1) * fr;
            morph.setLed(i, v);
        }
        morph.flushLeds();
        std::this_thread::yield();   // poll() blocks ~one frame period; paces itself
    }

    std::printf("\nshutting down...\n");
    morph.close();
    ma_device_uninit(&device);
    return 0;
}
