// morph-lyra — scanned synthesis for the Sensel Morph.
//
// The pad is a slow mass-spring string. Fingers press bumps and waves into
// it; each finger also carries an audio-rate scan head that reads the string
// as a wavetable, so the evolving shape IS the timbre. The LED strip shows
// the actual string displacement — you can watch your waves travel.
//
//   finger y      -> pitch (A minor pentatonic, 2 octaves, top = high)
//   finger x      -> where you deform the string + stereo pan
//   force         -> how deep you press the string (drives the timbre)
//   area          -> width of the bump (fingertip = narrow, thumb = wide)
//   orientation   -> detune of a second scan head (twist for shimmer)
//   release       -> the string keeps ringing; notes fade over ~2 s
#include "lyra.h"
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
    static_cast<Lyra*>(dev->pUserData)->render(static_cast<float*>(out), frames);
}

int main() {
    std::signal(SIGINT, onSigint);

    Lyra engine(SAMPLE_RATE);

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
    std::printf("morph-lyra: press waves into the string. ctrl-c to quit.\n");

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
            float pos = (nLeds > 1) ? (float)i * (Lyra::NLED - 1) / (nLeds - 1) : 0.f;
            int   a   = std::min((int)pos, Lyra::NLED - 2);
            float fr  = pos - a;
            morph.setLed(i, engine.ledLevel(a) * (1.f - fr) + engine.ledLevel(a + 1) * fr);
        }
        morph.flushLeds();
        std::this_thread::yield();   // poll() blocks ~one frame period; paces itself
    }

    std::printf("\nshutting down...\n");
    morph.close();
    ma_device_uninit(&device);
    return 0;
}
