#include "sketch.h"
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

static std::atomic g_running{true};
static void onSigint(int) { g_running = false; }

static void audioCallback(ma_device* dev, void* out, const void*, ma_uint32 frames) {
    static_cast<Sketch*>(dev->pUserData)->render(static_cast<float*>(out), frames);
}

int main() {
    std::signal(SIGINT, onSigint);

    Sketch engine(SAMPLE_RATE);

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
    std::printf("morph-sketch: press to hear sines. ctrl-c to quit.\n");

    const float W = morph.widthMm();
    const float H = morph.heightMm();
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
            float pos = (nLeds > 1) ? static_cast<float>(i) * (Sketch::NLED - 1) / (nLeds - 1) : 0.f;
            int   a   = std::min(static_cast<int>(pos), Sketch::NLED - 2);
            float fr  = pos - a;
            morph.setLed(i, (engine.ledLevel(a) * (1.f - fr)) + (engine.ledLevel(a + 1) * fr));
        }
        morph.flushLeds();
        std::this_thread::yield();   // poll() blocks ~one frame period; paces itself
    }

    std::printf("\nshutting down...\n");
    morph.close();
    ma_device_uninit(&device);
    return 0;
}
