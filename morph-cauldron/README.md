# morph-cauldron

A self-oscillating feedback cave for the [Sensel Morph](https://sensel.com).
Eight delay lines tuned to an A9 chord (A1 E2 A2 C#3 E3 G3 B3 D4) are
cross-coupled through an energy-preserving Householder matrix with a `tanh`
saturator and damping filter *inside the loop*.

Total finger force is the fire under the pot: it raises the global loop gain
from 0.92 (gentle ringing, seconds of decay) past unity to ~1.19 — at which
point the network stops being a reverb and becomes an oscillator, howling the
chord, bounded only by the in-loop saturator. Release, and it cools back down
to embers. Light touches blow bandpassed noise into the network ("stirring");
each finger also grabs the resonator under it and can drag its pitch around
by a full octave (slewed delay time → true Doppler glisses) or twist to
warble it.

## Mapping

| Morph dimension       | Controls                                            |
|-----------------------|-----------------------------------------------------|
| finger `x`            | which of the 8 resonators you grab / noise position |
| finger `y`            | grabbed resonator pitch ±1 octave; breath color and loop brightness (top = screamy, bottom = dark) |
| `total_force` (sum)   | excitation level **and** loop gain — press past unity and it self-oscillates |
| ellipse `orientation` | twist to warble the grabbed line (delay wobble)     |
| LED strip             | energy of each resonator, 3 LEDs per line — the cauldron breathing |

## Architecture

- **Control (~250 Hz):** contacts → atomic touch slots → LEDs from the
  per-line energy followers.
- **Audio (RT):** per-finger noise exciters (xorshift + SVF bandpass) →
  8-line FDN with fractional, slew-limited delays, Householder feedback,
  in-loop damping, saturation and DC blocking. No allocation, locks, or I/O.

## Build

```sh
cd morph-cauldron
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/morph-cauldron
```

Requires CMake, a C++17 compiler, and network access on first configure
(miniaudio is fetched). The Sensel API C++ binding is built from a sibling
checkout by default; pass `-DSENSEL_API_DIR=/path/to/sensel-api` to use a
different local copy. Runs natively on arm64.
