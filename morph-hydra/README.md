# morph-hydra

Twelve heads, one body. morph-cauldron's bigger sibling: a living feedback
organism for the [Sensel Morph](https://sensel.com).

Twelve delay lines tuned to the **harmonic series of A (55 Hz)** — not a
chord — are cross-coupled through an energy-preserving Householder matrix, so
the network self-oscillates like one enormous string, and bending a head
glisses *between overtones* of the drone (throat-singing style). Loop gain is
normalized per head (`g^(period_h/period_0)`), so strikes on any harmonic
ring with the same decay time and eruptions bloom across the whole series.

Three ways to excite it, straight from natural gestures:

- **tap** — a raised-cosine pluck one head-period long: tuned percussion that
  rings for seconds
- **rub / drag** — velocity-sensitive bowing, bandpassed noise near the head
  you're crossing
- **press** — breath noise, coloured by height on the pad

And three self-oscillation regimes, chosen by how hard you lean:

1. **ring** — gentle: strikes and bows decay naturally
2. **breathe** — moderate: the loop crosses unity, but a fatigue model (the
   hydra's lungs) charges while the network roars, chokes the loop when full,
   drains through a pause and lets go — a guaranteed limit cycle. It erupts,
   collapses, and erupts again, all by itself, faster and angrier the harder
   you press.
3. **howl** — heavy: the duck grows too shallow to pull the loop below unity
   and the scream sustains, with a pumping edge.

Crush it (2+ heavy fingers, past the gain ceiling) and the in-loop `tanh`
morphs into a **wavefolder** — the fold's new harmonics land back on the
tuned heads and the howl turns to a scream. Twist a finger and each head's
output cross-modulates its neighbour's delay time at audio rate: chorus at
small angles, metallic FM chaos at full twist.

## Mapping

| Morph dimension       | Controls                                              |
|-----------------------|-------------------------------------------------------|
| finger `x`            | which harmonic head you strike / bow / grab           |
| finger `y`            | bend the grabbed head ±1 octave (overtone melodies); breath colour + loop brightness |
| tap                   | mallet strike                                         |
| rub / drag speed      | bowing intensity                                      |
| `total_force` (sum)   | the fire: ring → breathe → howl → (crush) fold-scream |
| ellipse `orientation` | twist: neighbour cross-mod, chorus → FM chaos         |
| LED strip             | energy per head (2 LEDs each); the strip dims as the hydra exhales |

## Architecture

- **Control (~250 Hz):** contacts → atomic touch slots (plus per-contact rub
  velocity and tap detection) → LEDs from per-head energy × breath state.
- **Audio (RT):** per-finger pluck/bow/breath exciters → 12-line FDN with
  fractional slewed delays, audio-rate neighbour cross-modulation,
  RT-normalized Householder feedback, fatigue-driven breathing AGC, morphing
  tanh/wavefolder saturation, DC blocking. No allocation, locks, or I/O.

## Build

```sh
cd morph-hydra
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/morph-hydra
```

Requires CMake, a C++17 compiler, and network access on first configure
(miniaudio is fetched). The Sensel API C++ binding is built from a sibling
checkout by default; pass `-DSENSEL_API_DIR=/path/to/sensel-api` to use a
different local copy. Runs natively on arm64.
