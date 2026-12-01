# Lizard Stutter

Tempo-synced buffer effects for the Lizard JUCE family: **stutter**, **half speed**,
**tape stop**, **reverse** and **gate**. Pick a pattern with the Pattern parameter
(automatable) or hold a MIDI note to trigger one live.

## Files
- `CMakeLists.txt` — JUCE plugin (VST3, accepts MIDI), using the repo's shared `../JUCE` submodule
- `Source/DSP/StutterEngine.h` — the whole DSP core, JUCE-independent, header-only
- `Source/PluginProcessor.*` — AudioProcessor, APVTS layout, host tempo and MIDI plumbing
- `Source/PluginEditor.*` — three selectors and five knobs
- `test/test_stutter.cpp` — standalone unit tests, no JUCE needed

```
cd test
g++ -std=c++17 -O2 -Wall test_stutter.cpp -o t && ./t
```

## How it works
The input is recorded into a ring buffer all the time. A **cycle** is `Length`
long (1/16 to 1 bar). Each pattern is a function of the position inside the cycle
that returns a read delay and a gain; the output reads the buffer that far back.
Every delay is zero or positive, so the plugin adds no latency.

| Pattern | What it does in each cycle |
|---|---|
| Off | Dry signal, bit-identical |
| Stutter | Repeats the first `Division` slice of the cycle |
| Half Speed | Plays from the cycle start at `Speed` × normal rate (lower pitch) |
| Tape Stop | Rate falls from 1 to 0 over the cycle; `Curve` < 1 brakes late, > 1 brakes early |
| Reverse | Plays backwards from the cycle start |
| Gate | Opens for `Duty` of every `Division` step, silent otherwise |

`Smooth` fades the output in and out around every jump and gate edge (0–20 ms)
to remove clicks. Changing pattern crossfades over 10 ms.

### Sync and triggering
- **Pattern parameter**: the cycle follows the host's song position while the
  transport plays, and free-runs at the host tempo when it is stopped.
- **MIDI notes 60–64** (C3–E3 in JUCE/Ableton naming, C5–E5 in FL Studio):
  Stutter, Half Speed, Tape Stop, Reverse, Gate. While a note is held it overrides
  the Pattern parameter and its cycle starts at the note-on, so a tape stop always
  begins where you press the key. The newest held note wins; releasing all notes
  returns to the Pattern parameter. Other notes are ignored.
- "1 bar" means 4 beats; the host time signature is not read. Tempo is clamped
  to 30–300 BPM.

## Parameters
Pattern (Off) · Length 1/16 – 1 bar (1/4) · Division 1/4 – 1/64 (1/16)
· Speed 0.25–0.95× (0.5) · Curve 0.3–3 (1) · Duty 0.05–0.95 (0.5)
· Smooth 0–20 ms (3) · Mix 0–1 (1).

## Factory presets
Sixteen presets in the host's preset menu and the editor's Preset box. Apart from
Init, they push the patterns into textures: cycles so short that repeats become
tones, delay sawtooths that detune, and partial Mix that layers the mangled copy
under the dry signal. Times below are at 120 BPM.

| Preset | Pattern | What it does |
|---|---|---|
| Init | Off | Default state, dry |
| Machine Gun Downbeat | Stutter 1 bar ÷ 1/32 | The first 1/32 of the bar, 64 times |
| Buzz Saw | Stutter 1/4 ÷ 1/64, no smoothing | 31 ms loop: a hard 32 Hz drone |
| Grain Cloud | Stutter 1/8 ÷ 1/64, 20 ms, 60% mix | Triangle-windowed grains under the dry |
| Detune Shimmer | Half Speed 1/16 at ×0.95, 50% mix | −0.9 semitone grains, chorus-like |
| Sub Ghost | Half Speed 1/8 at ×0.5, 45% mix | Octave-down shadow on every 1/8 |
| Basement | Half Speed 1/16 at ×0.25 | Two octaves down, each 1/16 stretched from its first 31 ms |
| Laser Zaps | Tape Stop 1/16, curve 3 | Every 1/16 brakes hard and early |
| Rubber Band | Tape Stop 1/8, curve 0.3, 70% mix | Holds speed, then whips down |
| Power Down | Tape Stop 1 bar, curve 2.2 | The whole bar sags to a halt |
| Backmask Halo | Reverse 1 bar, 40% mix | The previous bar backwards under the dry |
| Tape Scrub | Reverse 1/16 | Back-and-forth chatter |
| Inside Out | Reverse 1/2 | Half bars played backwards |
| Morse Code | Gate ÷ 1/64, 12% duty | 4 ms blips |
| Helicopter | Gate ÷ 1/32, 15 ms smooth | Fully rounded chop, a 16 Hz flutter |
| Pulse Accent | Gate ÷ 1/8, 8% duty, 55% mix | Dry ducked, with a punch on every 1/8 |

## Building the plugin
Builds run on GitHub Actions (**Build VST**): every push to `main` that touches
`lizard_stutter/` builds the VST3 for macOS and Windows and publishes it as the
`lizard_stutter-latest` release.
