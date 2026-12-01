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

## Building the plugin
Builds run on GitHub Actions (**Build VST**): every push to `main` that touches
`lizard_stutter/` builds the VST3 for macOS and Windows and publishes it as the
`lizard_stutter-latest` release.
