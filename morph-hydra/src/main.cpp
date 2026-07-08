// morph-hydra — twelve heads, one body. A living feedback organism for the
// Sensel Morph, grown from morph-cauldron.
//
// Twelve delay lines tuned to the harmonic series of A (55 Hz) feed back
// through a morphing saturator with a slow breathing gain regulator in the
// loop. Tap a head to strike it, rub to bow it, press to blow into it —
// and lean on the pad to move through three regimes: ringing, BREATHING
// (it erupts and collapses by itself), and sustained howling. Crush it with
// two or more heavy fingers and the saturator folds into a scream.
//
//   finger x      -> which harmonic head you strike/bow/grab
//   finger y      -> bend the grabbed head ±1 octave (overtone glisses);
//                    breath colour and loop brightness (top = bright)
//   tap           -> mallet strike (rings for seconds)
//   rub / drag    -> bowing, velocity-sensitive
//   total force   -> the fire: ring -> breathe -> howl -> (crush) fold-scream
//   orientation   -> twist for neighbour cross-modulation: chorus -> FM chaos
//   LED strip     -> energy per head (2 LEDs each), dimming as the hydra exhales
#include "hydra.h"
#include <sensel/morph.h>
#include "hydra_touch.h"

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
    static_cast<Hydra*>(dev->pUserData)->render(static_cast<float*>(out), frames);
}

int main() {
    std::signal(SIGINT, onSigint);

    Hydra engine(SAMPLE_RATE);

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
    std::printf("morph-hydra: tap to strike, rub to bow, press until it breathes. ctrl-c to quit.\n");

    const float W = morph.widthMm(), H = morph.heightMm();
    const int   nLeds = morph.numLeds();
    std::vector<Contact> contacts;
    HydraTouchTracker tracker;
    auto lastPub = std::chrono::steady_clock::now();

    while (g_running) {
        int n = morph.poll(contacts);
        if (n >= 0) {
            auto now = std::chrono::steady_clock::now();
            float dt = std::chrono::duration<float>(now - lastPub).count();
            lastPub = now;
            tracker.publish(contacts, engine.touches(), W, H, dt);
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            continue;
        }
        // 2 LEDs per head; the whole strip dims while the hydra exhales
        float exhale = 0.25f + 0.75f * (1.f - engine.breath());
        for (int i = 0; i < nLeds; ++i) {
            int head = std::min(Hydra::NHEAD - 1,
                                i * Hydra::NHEAD / std::max(1, nLeds));
            morph.setLed(i, engine.headLevel(head) * exhale);
        }
        morph.flushLeds();
        std::this_thread::yield();   // poll() blocks ~one frame period; paces itself
    }

    std::printf("\nshutting down...\n");
    morph.close();
    ma_device_uninit(&device);
    return 0;
}
