# morph-knot

Pulse trains into a complex-modulated delay graph for the
[Sensel Morph](https://sensel.com).

Sixteen fractional delay nodes form a feedback network that can behave like a
ring, a star, a mirror maze, or a torn set of long jumps. Each finger creates
a deterministic pulse train and sends it into nearby delay lines. Short,
high touches become audio-rate teeth and metallic combs; low touches become
sparse trigger patterns that leave long feedback shadows. Press hard and the
loop crosses unity; twist and the graph tears into jump connections with
audio-rate delay FM; crush it and the in-loop saturator folds. The pressure
curve has a dead zone before unity, so light touches chatter and ring instead
of immediately avalanching into broadband feedback.

The delay offsets and routing gains are modulated by a complex function:

```text
f(z) = c1 z + c2 z^2 + c3 conj(z)^3 + 1 / (1 - p z)
```

The Sensel data moves the coefficients: x/y rotate the polynomial angles,
force and area set magnitudes, and orientation moves the rational pole. Each
delay read also passes through a tuned resonator before it re-enters the graph,
which gives the feedback somewhere pitched to gather before it folds. No
filtered noise is used; the whole instrument is pulses, feedback, complex
modulation, resonators, and saturation.

## Mapping

| Morph dimension       | Controls                                              |
|-----------------------|-------------------------------------------------------|
| finger `x`            | graph node grabbed / injection position               |
| finger `y`            | pulse-train rate and delay length: top = fast/metallic, bottom = sparse/cavernous |
| `total_force`         | pulse amplitude, complex coefficient magnitude, feedback heat with a firmer self-oscillation threshold |
| `area`                | pulse width and topology spread                       |
| ellipse `orientation` | pulse skew, rational pole motion, graph tear / delay FM |
| LED strip             | node energy, touch pull, and torn jump flicker         |

## Architecture

- **Control (~250 Hz):** contacts -> atomic touch slots -> LEDs from per-node
  energy plus topology tear state.
- **Audio (RT):** per-finger pulse trains -> 16 fractional delay nodes ->
  complex-function delay/routing modulation -> per-node resonators -> morphing
  ring/star/wormhole feedback -> trimmed loop gain, in-loop lowpass,
  tanh-to-wavefolder saturation, DC blocking, stereo pan. No allocation,
  locks, random generators, filtered-noise exciters, or I/O in `render()`.

## Build

```sh
cd morph-knot
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/morph-knot
```

Requires CMake, a C++17 compiler, and network access on first configure
(miniaudio is fetched). The Sensel API C++ binding is built from a sibling
checkout by default; pass `-DSENSEL_API_DIR=/path/to/sensel-api` to use a
different local copy. Runs natively on arm64.
