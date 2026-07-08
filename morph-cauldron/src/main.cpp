// morph-cauldron — a self-oscillating feedback cave for the Sensel Morph.
//
// Eight tuned delay lines cross-coupled into a feedback network with a
// saturator in the loop. Light touches blow filtered noise into the pot and
// hear it ring; pressing hard raises the loop gain past unity and the whole
// network self-oscillates into a howling A9 chord. Grab a line and drag it.
//
//   finger x      -> which of the 8 resonators you grab / where noise enters
//   finger y      -> bends the grabbed resonator ±1 octave; also breath color
//                    and loop brightness (top = screamy, bottom = dark)
//   total force   -> the fire: excitation level AND loop gain (press past
//                    unity and it self-oscillates; release and it cools)
//   orientation   -> twist to warble the grabbed line (delay wobble)
//   LED strip     -> energy of each resonator (3 LEDs per line)
#include "cauldron.h"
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
    static_cast<Cauldron*>(dev->pUserData)->render(static_cast<float*>(out), frames);
}

int main() {
    std::signal(SIGINT, onSigint);

    Cauldron engine(SAMPLE_RATE);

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
    std::printf("morph-cauldron: stir gently, then press hard until it howls. ctrl-c to quit.\n");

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
            int   line  = std::min(Cauldron::NLINE - 1, i * Cauldron::NLINE / std::max(1, nLeds));
            float shape = (i % 3 == 1) ? 1.f : 0.65f;   // brighter center per group
            morph.setLed(i, engine.lineLevel(line) * shape);
        }
        morph.flushLeds();
        std::this_thread::yield();   // poll() blocks ~one frame period; paces itself
    }

    std::printf("\nshutting down...\n");
    morph.close();
    ma_device_uninit(&device);
    return 0;
}
