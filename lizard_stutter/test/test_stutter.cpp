// Standalone unit test for lizard::StutterEngine — NO JUCE required.
// Build:  g++ -std=c++17 -O2 -Wall test_stutter.cpp -o t && ./t   (exit 0 = pass)
//
// At 48 kHz and 120 BPM a beat is exactly 24000 samples, so every pattern's read
// position is a whole number of samples and the expected output can be checked
// sample for sample against the input ramp.
#include "StutterEngine.h"
#include <cstdio>
#include <cmath>
#include <vector>

static int failures = 0;
#define CHECK(cond, msg) do { if (!(cond)) { std::printf("FAIL: %s\n", msg); ++failures; } \
                              else { std::printf("ok:   %s\n", msg); } } while (0)

static constexpr double kSr = 48000.0;
static constexpr int    kBeat = 24000;   // samples per beat at 120 BPM

// Distinct value per sample so any read position can be identified.
static float ramp (int n) { return (float) ((n % 100000) * 1e-5); }

struct Run
{
    std::vector<float> in, out;
};

// Renders n samples of the ramp (mono) in 128-sample blocks, transport stopped
// (free-running from beat 0). `onBlock (engine, firstSample)` runs before each block.
template <typename Fn>
static Run render (const lizard::StutterParams& p, int n, Fn&& onBlock)
{
    lizard::StutterEngine e;
    e.prepare (kSr, 1);
    e.setParams (p);
    Run r;
    r.in.resize ((size_t) n);
    for (int i = 0; i < n; ++i) r.in[(size_t) i] = ramp (i);
    r.out = r.in;
    for (int pos = 0; pos < n; pos += 128)
    {
        onBlock (e, pos);
        e.setTransport (120.0, false, 0.0);
        float* ch[1] = { r.out.data() + pos };
        e.process (ch, 1, std::min (128, n - pos));
    }
    return r;
}

static Run render (const lizard::StutterParams& p, int n)
{
    return render (p, n, [] (lizard::StutterEngine&, int) {});
}

static lizard::StutterParams sharp (int pattern)
{
    lizard::StutterParams p;
    p.pattern = pattern;
    p.smoothMs = 0.0f;
    return p;
}

int main()
{
    const int n = 4 * kBeat;

    {
        auto r = render (sharp (lizard::kOff), n);
        bool same = true;
        for (int i = 0; i < n; ++i) if (r.out[(size_t) i] != r.in[(size_t) i]) same = false;
        CHECK (same, "Off passes input through bit-identical");
    }
    {
        // Length 1 beat, Division 1/16 (6000 samples): every slice repeats slice 0 of its beat.
        auto r = render (sharp (lizard::kStutter), n);
        bool ok = true;
        for (int i = 0; i < n; ++i)
        {
            const int beatStart = (i / kBeat) * kBeat;
            const int expect = beatStart + (i - beatStart) % 6000;
            if (std::abs (r.out[(size_t) i] - ramp (expect)) > 1e-6f) ok = false;
        }
        CHECK (ok, "Stutter repeats the first 1/16 of each beat");
    }
    {
        auto r = render (sharp (lizard::kHalfSpeed), n);
        bool ok = true;
        for (int i = 0; i < n; i += 2)
        {
            const int beatStart = (i / kBeat) * kBeat;
            if (std::abs (r.out[(size_t) i] - ramp (beatStart + (i - beatStart) / 2)) > 1e-6f) ok = false;
        }
        CHECK (ok, "Half Speed reads at half rate from each cycle start");
    }
    {
        auto r = render (sharp (lizard::kReverse), n);
        bool ok = true;
        for (int i = kBeat; i < n; ++i)
        {
            const int beatStart = (i / kBeat) * kBeat;
            if (std::abs (r.out[(size_t) i] - ramp (beatStart - (i - beatStart))) > 1e-6f) ok = false;
        }
        CHECK (ok, "Reverse plays backwards from each cycle start");
    }
    {
        auto p = sharp (lizard::kTapeStop);
        p.curve = 1.0f;
        auto r = render (p, n);
        // travelled(x) = L (1 - (1 - x/L)^2) / 2, so the source index is beatStart + travelled.
        double worst = 0.0;
        for (int i = kBeat; i < 2 * kBeat; ++i)
        {
            const double x = (double) (i - kBeat), t = x / kBeat;
            const double src = kBeat + kBeat * (1.0 - (1.0 - t) * (1.0 - t)) / 2.0;
            const double expect = ramp ((int) src) + (src - std::floor (src)) * 1e-5;
            worst = std::max (worst, std::abs ((double) r.out[(size_t) i] - expect));
        }
        CHECK (worst < 2e-6, "Tape Stop follows the (1 - t)^curve slow-down");
    }
    {
        auto p = sharp (lizard::kGate);
        p.duty = 0.25f;
        auto r = render (p, n);
        bool ok = true;
        for (int i = 0; i < n; ++i)
        {
            const bool open = (i % 6000) < 1500;
            if (open  && r.out[(size_t) i] != r.in[(size_t) i]) ok = false;
            if (!open && r.out[(size_t) i] != 0.0f) ok = false;
        }
        CHECK (ok, "Gate opens for duty x 1/16 and is silent otherwise");
    }
    {
        // Smooth 3 ms fades each slice edge: the sample at every jump is silent.
        lizard::StutterParams p; p.pattern = lizard::kStutter; p.smoothMs = 3.0f;
        auto r = render (p, n);
        bool ok = true;
        for (int i = 6000; i < n; i += 6000) if (std::abs (r.out[(size_t) i]) > 1e-6f) ok = false;
        CHECK (ok, "Smooth fades the output to zero at every stutter jump");
    }
    {
        // A MIDI note starts its own cycle at the note-on; release returns to the dry signal.
        const int on = 10 * 128, off = on + 188 * 128;   // both on block starts
        auto r = render (sharp (lizard::kOff), 3 * kBeat, [&] (lizard::StutterEngine& e, int pos)
        {
            if (pos == on)  e.noteOn (lizard::kFirstNote);      // Stutter
            if (pos == off) e.noteOff (lizard::kFirstNote);
        });
        bool ok = true;
        for (int i = on; i < on + kBeat; ++i)   // first 1-beat cycle of the note
            if (std::abs (r.out[(size_t) i] - ramp (on + (i - on) % 6000)) > 1e-6f) ok = false;
        bool dry = true;
        for (int i = off + 481; i < 3 * kBeat; ++i) if (r.out[(size_t) i] != r.in[(size_t) i]) dry = false;
        CHECK (ok,  "MIDI note 60 stutters from the note-on sample");
        CHECK (dry, "note-off crossfades back to a bit-identical dry path");
    }
    {
        // Notes outside 60..64 are ignored.
        auto r = render (sharp (lizard::kOff), kBeat, [] (lizard::StutterEngine& e, int pos)
        { if (pos == 0) { e.noteOn (59); e.noteOn (65); } });
        bool same = true;
        for (int i = 0; i < kBeat; ++i) if (r.out[(size_t) i] != r.in[(size_t) i]) same = false;
        CHECK (same, "notes outside 60..64 do nothing");
    }
    {
        // Host sync: when the host jumps to ppq 0.5 the cycle is half done, so the
        // 1/16 stutter plays slice 0 of the beat (samples 0..5999), not the live input.
        lizard::StutterEngine e; e.prepare (kSr, 1); e.setParams (sharp (lizard::kStutter));
        std::vector<float> buf (6000);
        e.setTransport (120.0, true, 0.0);
        std::vector<float> pre ((size_t) kBeat, 0.0f);
        for (int i = 0; i < kBeat; ++i) pre[(size_t) i] = ramp (i);
        float* c0[1] = { pre.data() };
        e.process (c0, 1, 12000);               // beats 0 .. 0.5 recorded
        for (int i = 0; i < 6000; ++i) buf[(size_t) i] = ramp (12000 + i);
        e.setTransport (120.0, true, 0.5);
        float* c1[1] = { buf.data() };
        e.process (c1, 1, 6000);
        bool ok = true;
        for (int i = 0; i < 6000; ++i) if (std::abs (buf[(size_t) i] - ramp (i)) > 1e-6f) ok = false;
        CHECK (ok, "host position decides which slice is live");
    }
    {
        // Every pattern at every length stays finite and bounded, stereo, 44.1 kHz, mix 0.5.
        bool fine = true;
        for (int pat = 0; pat < lizard::kNumPatterns; ++pat)
            for (int len = 0; len < 5; ++len)
            {
                lizard::StutterParams p; p.pattern = pat; p.lengthIdx = len; p.mix = 0.5f;
                lizard::StutterEngine e; e.prepare (44100.0, 2); e.setParams (p);
                std::vector<float> l (512), rr (512);
                for (int b = 0; b < 400; ++b)
                {
                    for (int i = 0; i < 512; ++i)
                        l[(size_t) i] = rr[(size_t) i] = 0.9f * (float) std::sin (0.05 * (b * 512 + i));
                    e.setTransport (93.0, true, b * 512 * 93.0 / 60.0 / 44100.0);
                    float* ch[2] = { l.data(), rr.data() };
                    e.process (ch, 2, 512);
                    for (int i = 0; i < 512; ++i)
                        if (!std::isfinite (l[(size_t) i]) || std::abs (l[(size_t) i]) > 1.0f) fine = false;
                }
            }
        CHECK (fine, "all patterns/lengths stay finite and within input peak");
    }

    std::printf (failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
    return failures ? 1 : 0;
}
