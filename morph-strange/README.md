# morph-strange

A swarm of coupled strange attractors for the [Sensel Morph](https://sensel.com).
Every finger spawns a Lorenz system integrated at audio rate (RK2, subdivided
at high pitch): its time scale is the pitch, its `rho` parameter sets how
chaotic it is — from decaying spirals on the left edge of the pad to
full-blown chaos on the right.

The wild part is the coupling: all oscillators are pulled toward the swarm's
mean field with a strength proportional to finger force. Touch lightly and
each finger is an independent chaotic voice; press hard and the swarm drags
itself into synchrony — a screaming quasi-unison that falls apart again as
you let go. A tracking bandpass filter per oscillator lets a fingertip sound
like a focused reedy tone, while flattening your finger smears it into raw
broadband chaos.

## Mapping

| Morph dimension       | Controls                                              |
|-----------------------|-------------------------------------------------------|
| finger `y`            | pitch / time scale (top = high, ~40 Hz .. 1.2 kHz)    |
| finger `x`            | chaos amount (left = calm, right = wild) + stereo position |
| `total_force`         | loudness **and** swarm coupling — press to synchronize |
| `area`                | fingertip = focused tone, flat finger = raw chaos     |
| ellipse `orientation` | twist to spin the sound around the stereo field (±6 Hz) |
| LED strip             | one flickering ember per finger, jittering with its chaos |

## Architecture

- **Control (~250 Hz):** contacts → atomic touch slots → LED image from the
  per-oscillator chaos followers.
- **Audio (RT):** per-finger Lorenz integration with divergence guards,
  mean-field coupling, tracking SVF bandpass, equal-power spinning pan,
  DC block + soft clip. No allocation, locks, or I/O.

## Build

```sh
cd morph-strange
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/morph-strange
```

Requires CMake, a C++17 compiler, and network access on first configure
(miniaudio is fetched). The Sensel API C++ binding is built from a sibling
checkout by default; pass `-DSENSEL_API_DIR=/path/to/sensel-api` to use a
different local copy. Runs natively on arm64.
