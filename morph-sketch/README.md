# morph-lyra

Scanned synthesis for the [Sensel Morph](https://sensel.com). The pad is a
slow, damped mass-spring string (96 masses, ~3 kHz physics). Your fingers
press bumps and waves into it; each finger also carries a pair of audio-rate
scan heads that read the string as a wavetable — so the evolving *shape of
the string is the timbre*. Hold still and it sings a steady tone; wiggle and
the waveform (not just the pitch) morphs; lift off and the string keeps
ringing while the note fades over ~2 s.

The string is mildly nonlinear (cubic stiffening), so hard presses sharpen
the bumps and brighten the sound.

## Mapping

| Morph dimension       | Controls                                          |
|-----------------------|---------------------------------------------------|
| finger `y`            | pitch — A minor pentatonic, 2 octaves, top = high |
| finger `x`            | where the string is deformed + stereo pan         |
| `total_force`         | how deep the finger presses (drives the timbre)   |
| `area`                | bump width (fingertip = narrow, thumb = wide)     |
| ellipse `orientation` | detune of the second scan head (twist to shimmer) |
| LED strip             | live string displacement — watch your waves travel|

## Architecture

Two threads, same rule as the other apps — *the audio thread never
allocates, locks, or does I/O*:

- **Control (~250 Hz):** read contacts → publish normalized values into
  atomic touch slots → mirror the string shape onto the LEDs.
- **Audio (RT):** claim voices from the slots, step the string physics every
  16 samples, scan it per voice with cubic interpolation, DC-block + soft
  clip.

## Build

```sh
cd morph-sketch
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/morph-sketch
```

Requires CMake, a C++17 compiler, and network access on first configure
(miniaudio is fetched). The Sensel API C++ binding is built from a sibling
checkout by default; pass `-DSENSEL_API_DIR=/path/to/sensel-api` to use a
different local copy. Runs natively on arm64.
