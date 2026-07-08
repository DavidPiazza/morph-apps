# Morph apps — experimental instruments for the Sensel Morph

Real-time sound engines built against the Sensel API C++ binding. Build every
instrument from the repo root (`cmake -B build && cmake --build build -j`), or
build any app folder as a standalone CMake project. The build prefers a sibling
Sensel API checkout and can be pointed elsewhere with
`-DSENSEL_API_DIR=/path/to/sensel-api`.

The apps run natively on arm64 (contacts only — no decompression lib), keep a hard
*no-allocation/locks/IO on the audio thread* rule, and use the LED strip as
a live display of the engine's internal state.

| app | engine | in one sentence |
|-----|--------|-----------------|
| [morph-cataret](morph-cataret/) | concatenative granular | a folder of audio becomes a 2D timbre atlas; fingers retrieve and granulate the nearest grains |
| [morph-lyra](morph-lyra/) | scanned synthesis | fingers press waves into a simulated string, and audio-rate scan heads read the living shape as a wavetable — the LEDs show the waves travel |
| [morph-cauldron](morph-cauldron/) | self-oscillating feedback network | eight chord-tuned delay lines with saturation in the loop; press hard enough and the reverb crosses unity gain and howls |
| [morph-hydra](morph-hydra/) | breathing feedback organism | cauldron's bigger sibling: 12 harmonic-series heads you strike/bow/blow, a fatigue model that makes self-oscillation erupt and collapse on its own, and a tanh→wavefolder morph when you crush it |
| [morph-strange](morph-strange/) | coupled chaos | one audio-rate Lorenz attractor per finger, mean-field coupled — press to drag the swarm into synchrony |
| [morph-knot](morph-knot/) | complex-modulated pulse delays | fingers fire pulse trains into resonant feedback delays whose timing and routing are warped by Morph-controlled complex functions |

`common/` holds the lock-free atomic touch bus and shared miniaudio translation
unit used by the newer apps. The Morph wrapper now lives in the Sensel API repo
as `sensel::morph`; `tools/morph-unstick.c` remains here as a standalone
one-liner (`cc -O2 -o morph-unstick tools/morph-unstick.c &&
./morph-unstick /dev/cu.usbmodemXXXX`) for manual recovery.
