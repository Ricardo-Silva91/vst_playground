// lizard::StutterEngine — tempo-synced buffer effects (stutter, half speed,
// tape stop, reverse, gate). JUCE-free, header-only, no allocation in process().
//
// Model: the input is always recorded into a ring buffer. Each pattern is a pure
// function of the position in its cycle (in beats) that returns a read delay
// ("offset", in beats) and a gain. The output reads the ring buffer at
// (now - offset). Every offset is >= 0, so there is no latency.
//
// A cycle is "Length" beats long. Patterns chosen by the Pattern parameter follow
// the host grid (cycle phase = song position mod Length). Patterns triggered by a
// MIDI note start their cycle at the note-on instead.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace lizard
{

enum Pattern { kOff = 0, kStutter, kHalfSpeed, kTapeStop, kReverse, kGate, kNumPatterns };

static constexpr double kLengthBeats[]   = { 0.25, 0.5, 1.0, 2.0, 4.0 };       // 1/16 .. 1 bar
static constexpr double kDivisionBeats[] = { 1.0, 0.5, 0.25, 0.125, 0.0625 };  // 1/4 .. 1/64
static constexpr int    kFirstNote       = 60;  // notes 60..64 trigger Stutter..Gate

struct StutterParams
{
    int   pattern     = kOff;
    int   lengthIdx   = 2;     // 1 beat
    int   divisionIdx = 2;     // 1/16
    float speed       = 0.5f;  // Half Speed playback rate
    float curve       = 1.0f;  // Tape Stop slow-down curve
    float duty        = 0.5f;  // Gate open fraction
    float smoothMs    = 3.0f;  // fade at every jump / gate edge
    float mix         = 1.0f;
};

class StutterEngine
{
public:
    static constexpr int    kMaxChannels = 2;
    static constexpr double kMinBpm      = 30.0;
    static constexpr double kMaxBpm      = 300.0;
    static constexpr double kSwitchMs    = 10.0;  // crossfade when the active pattern changes

    void prepare (double sampleRate, int numChannels)
    {
        sr = sampleRate;
        numCh = std::min (numChannels, kMaxChannels);
        // Reverse reads back 2 x Length; the longest Length is 1 bar at kMinBpm.
        const double maxSeconds = 2.0 * 4.0 * 60.0 / kMinBpm;
        size = (int) std::ceil (maxSeconds * sr) + 4;
        for (auto& b : ring) b.assign ((size_t) size, 0.0f);
        reset();
    }

    void reset()
    {
        for (auto& b : ring) std::fill (b.begin(), b.end(), 0.0f);
        w = 0;
        beatPos = 0.0;
        numHeld = 0;
        cur  = { p.pattern, false, 0.0 };
        prev = cur;
        xfade = 1.0;
        started = false;
    }

    void setParams (const StutterParams& np) { p = np; }

    // Call once per block before process(). When the host is playing, the cycle
    // follows its song position; otherwise it free-runs at the given tempo.
    void setTransport (double bpm, bool playing, double ppq)
    {
        tempo = std::clamp (bpm, kMinBpm, kMaxBpm);
        if (playing) beatPos = ppq;
    }

    void noteOn (int note)
    {
        if (patternForNote (note) == kOff) return;
        noteOff (note);
        if (numHeld < kMaxHeld) held[numHeld++] = note;
    }

    void noteOff (int note)
    {
        int j = 0;
        for (int i = 0; i < numHeld; ++i)
            if (held[i] != note) held[j++] = held[i];
        numHeld = j;
    }

    int activePattern() const { return cur.pattern; }

    void process (float* const* ch, int numChannels, int n)
    {
        const int nc = std::min (numChannels, numCh);
        const double beatsPerSample = tempo / 60.0 / sr;
        const double samplesPerBeat = 1.0 / beatsPerSample;
        const double xfStep = 1.0 / (kSwitchMs * 0.001 * sr);
        const double fadeBeats = (double) p.smoothMs * 0.001 * tempo / 60.0;
        const float mix = p.mix;

        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < nc; ++c) ring[(size_t) c][(size_t) w] = ch[c][i];

            // Which pattern should be playing: the newest held note, else the parameter.
            const bool fromNote = numHeld > 0;
            const int want = fromNote ? patternForNote (held[numHeld - 1]) : p.pattern;
            if (want != cur.pattern || fromNote != cur.fromNote
                || (fromNote && held[numHeld - 1] != curNote))
            {
                prev = cur;
                cur = { want, fromNote, 0.0 };
                curNote = fromNote ? held[numHeld - 1] : -1;
                xfade = started ? 0.0 : 1.0;   // no fade-in from nothing after reset()
            }

            if (cur.pattern == kOff && xfade >= 1.0)
            {
                // Untouched input: keep the dry path bit-identical.
            }
            else
            {
                const Tap a = evaluate (cur, fadeBeats);
                Tap b { 0.0, 0.0 };
                double wa = 1.0;
                if (xfade < 1.0)
                {
                    b = evaluate (prev, fadeBeats);
                    wa = xfade;
                }
                for (int c = 0; c < nc; ++c)
                {
                    float wet = (float) (wa * a.gain * read (c, a.offset * samplesPerBeat));
                    if (wa < 1.0)
                        wet += (float) ((1.0 - wa) * b.gain * read (c, b.offset * samplesPerBeat));
                    ch[c][i] = ch[c][i] * (1.0f - mix) + wet * mix;
                }
            }

            started = true;
            xfade = std::min (1.0, xfade + xfStep);
            beatPos += beatsPerSample;
            cur.beats  += beatsPerSample;
            prev.beats += beatsPerSample;
            if (++w == size) w = 0;
        }
    }

private:
    struct Voice { int pattern; bool fromNote; double beats; };  // beats since trigger
    struct Tap   { double offset; double gain; };                // offset in beats

    static int patternForNote (int note)
    {
        const int idx = note - kFirstNote + 1;
        return (idx >= kStutter && idx < kNumPatterns) ? idx : kOff;
    }

    // Linear fade-in after segStart and fade-out before segEnd.
    static double edgeGain (double x, double segStart, double segEnd, double fade)
    {
        const double f = std::min (fade, 0.5 * (segEnd - segStart));
        if (f <= 0.0) return 1.0;
        return std::min (1.0, std::min (x - segStart, segEnd - x) / f);
    }

    Tap evaluate (const Voice& v, double fadeBeats) const
    {
        const double L = kLengthBeats[p.lengthIdx];
        // The epsilon (~0.00002 samples) absorbs rounding in the accumulated
        // position so cycle and slice edges land on the exact sample.
        const double pos = (v.fromNote ? v.beats : beatPos) + 1e-9;
        double x = std::fmod (pos, L);
        if (x < 0.0) x += L;

        switch (v.pattern)
        {
            case kStutter:
            {
                // Repeat the first slice of the cycle.
                const double S = std::min (kDivisionBeats[p.divisionIdx], L);
                const double segStart = std::floor (x / S) * S;
                const double segEnd = std::min (segStart + S, L);
                return { segStart, edgeGain (x, segStart, segEnd, fadeBeats) };
            }
            case kHalfSpeed:
                return { x * (1.0 - (double) p.speed), edgeGain (x, 0.0, L, fadeBeats) };
            case kTapeStop:
            {
                // Rate falls from 1 to 0 as (1 - t)^curve; the read head lags by
                // the distance it failed to travel.
                const double t = x / L, k = (double) p.curve + 1.0;
                const double travelled = L * (1.0 - std::pow (1.0 - t, k)) / k;
                return { x - travelled, edgeGain (x, 0.0, L, fadeBeats) };
            }
            case kReverse:
                // Play backwards from the cycle start.
                return { 2.0 * x, edgeGain (x, 0.0, L, fadeBeats) };
            case kGate:
            {
                const double D = std::min (kDivisionBeats[p.divisionIdx], L);
                const double segStart = std::floor (x / D) * D;
                const double openEnd = segStart + (double) p.duty * D;
                return { 0.0, x < openEnd ? edgeGain (x, segStart, openEnd, fadeBeats) : 0.0 };
            }
            default:
                return { 0.0, 1.0 };
        }
    }

    // Linear-interpolated read `delay` samples behind the newest sample.
    double read (int c, double delay) const
    {
        double pos = (double) w - delay;
        if (pos < 0.0) pos += size;
        const int i0 = (int) pos;
        const double frac = pos - i0;
        const int i1 = (i0 + 1 == size) ? 0 : i0 + 1;
        const auto& b = ring[(size_t) c];
        return b[(size_t) i0] + frac * (b[(size_t) i1] - b[(size_t) i0]);
    }

    static constexpr int kMaxHeld = 16;

    double sr = 44100.0, tempo = 120.0, beatPos = 0.0, xfade = 1.0;
    int numCh = 2, size = 0, w = 0;
    std::vector<float> ring[kMaxChannels];
    StutterParams p;
    Voice cur { kOff, false, 0.0 }, prev { kOff, false, 0.0 };
    int curNote = -1;
    bool started = false;
    int held[kMaxHeld] {};
    int numHeld = 0;
};

} // namespace lizard
