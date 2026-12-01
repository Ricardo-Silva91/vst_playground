#include <catch2/catch_all.hpp>
#include "PluginProcessor.h"
#include "TestHelpers.h"
#include <set>

static const char* const kParamIDs[] = { "pattern", "length", "division", "speed",
                                         "curve", "duty", "smooth", "mix" };

// Without a host play head the processor free-runs at 120 BPM: at 48 kHz a beat
// is 24000 samples and a 1/16 is 6000.

// ── Parameter tests ───────────────────────────────────────────────────────────

TEST_CASE("LizardStutter - parameters", "[lizard_stutter]")
{
    LizardStutterAudioProcessor proc;

    SECTION("all parameter IDs exist")
    {
        for (const char* id : kParamIDs)
        {
            INFO("Checking parameter: " << id);
            REQUIRE(proc.apvts.getParameter(id) != nullptr);
        }
    }

    SECTION("default values")
    {
        REQUIRE(getParam(proc.apvts, "pattern")  == Catch::Approx(0.f));   // Off
        REQUIRE(getParam(proc.apvts, "length")   == Catch::Approx(2.f));   // 1/4
        REQUIRE(getParam(proc.apvts, "division") == Catch::Approx(2.f));   // 1/16
        REQUIRE(getParam(proc.apvts, "speed")    == Catch::Approx(0.5f).margin(0.001f));
        REQUIRE(getParam(proc.apvts, "curve")    == Catch::Approx(1.f).margin(0.01f));
        REQUIRE(getParam(proc.apvts, "duty")     == Catch::Approx(0.5f).margin(0.001f));
        REQUIRE(getParam(proc.apvts, "smooth")   == Catch::Approx(3.f).margin(0.01f));
        REQUIRE(getParam(proc.apvts, "mix")      == Catch::Approx(1.f));
    }

    SECTION("accepts MIDI for pattern triggering")
    {
        REQUIRE(proc.acceptsMidi());
    }
}

// ── Audio processing tests ────────────────────────────────────────────────────

TEST_CASE("LizardStutter - audio processing", "[lizard_stutter]")
{
    SECTION("pattern Off is a bit-identical dry path")
    {
        LizardStutterAudioProcessor proc;
        juce::MidiBuffer midi;
        proc.prepareToPlay(48000.0, 256);
        for (int n = 0; n < 8; ++n)
        {
            juce::AudioBuffer<float> buf(2, 256), dry(2, 256);
            fillWithSine(buf, 100.f, 48000.0);
            dry.makeCopyOf(buf);
            proc.processBlock(buf, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < buf.getNumSamples(); ++i)
                    REQUIRE(buf.getSample(ch, i) == dry.getSample(ch, i));
        }
    }

    SECTION("Gate silences the closed part of every step")
    {
        LizardStutterAudioProcessor proc;
        juce::MidiBuffer midi;
        setParam(proc.apvts, "pattern", 5.f);   // Gate, 1/16 steps, duty 0.5
        proc.prepareToPlay(48000.0, 500);
        float openPeak = 0.f, closedPeak = 0.f;
        for (int n = 0; n < 48; ++n)            // one beat in 500-sample blocks
        {
            juce::AudioBuffer<float> buf(2, 500);
            fillWithSine(buf, 440.f, 48000.0, 0.8f);
            proc.processBlock(buf, midi);
            const int phase = (n * 500) % 6000;
            const float peak = buf.getMagnitude(0, 500);
            if (phase >= 500 && phase + 500 <= 2500)  openPeak   = std::max(openPeak, peak);
            if (phase >= 3500 && phase + 500 <= 5500) closedPeak = std::max(closedPeak, peak);
        }
        REQUIRE(openPeak > 0.5f);
        REQUIRE(closedPeak == 0.f);
    }

    SECTION("MIDI note 60 triggers Stutter while the Pattern parameter is Off")
    {
        LizardStutterAudioProcessor proc;
        proc.prepareToPlay(48000.0, 512);
        // A ramp makes every sample distinct, so a repeat is detectable.
        juce::AudioBuffer<float> buf(1, 12000), dry(1, 12000);
        for (int i = 0; i < 12000; ++i) buf.setSample(0, i, (float) i * 1e-4f);
        dry.makeCopyOf(buf);
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 100);
        setParam(proc.apvts, "smooth", 0.f);
        proc.processBlock(buf, midi);
        REQUIRE(buf.getSample(0, 50)          == dry.getSample(0, 50));     // before the note
        REQUIRE(buf.getSample(0, 100 + 6000)  == Catch::Approx(dry.getSample(0, 100)).margin(1e-5));
        REQUIRE(buf.getSample(0, 100 + 6500)  == Catch::Approx(dry.getSample(0, 600)).margin(1e-5));
    }

    SECTION("every pattern stays finite and bounded")
    {
        for (int pattern = 0; pattern < 6; ++pattern)
        {
            LizardStutterAudioProcessor proc;
            juce::MidiBuffer midi;
            setParam(proc.apvts, "pattern", (float) pattern);
            setParam(proc.apvts, "length", 4.f);
            proc.prepareToPlay(44100.0, 512);
            for (int n = 0; n < 200; ++n)
            {
                juce::AudioBuffer<float> buf(2, 512);
                fillWithSine(buf, 220.f, 44100.0, 0.9f);
                proc.processBlock(buf, midi);
                INFO("pattern " << pattern);
                REQUIRE(allFinite(buf));
                REQUIRE(allBounded(buf, 1.f));
            }
        }
    }

    SECTION("mono layout is supported")
    {
        LizardStutterAudioProcessor proc;
        juce::AudioProcessor::BusesLayout mono;
        mono.inputBuses.add(juce::AudioChannelSet::mono());
        mono.outputBuses.add(juce::AudioChannelSet::mono());
        REQUIRE(proc.checkBusesLayoutSupported(mono));
    }
}

// ── Preset tests ──────────────────────────────────────────────────────────────

TEST_CASE("LizardStutter - presets", "[lizard_stutter]")
{
    using Proc = LizardStutterAudioProcessor;

    SECTION("program list matches the preset table, names are unique")
    {
        Proc proc;
        REQUIRE(proc.getNumPrograms() == Proc::NUM_PRESETS);
        std::set<juce::String> names;
        for (int i = 0; i < Proc::NUM_PRESETS; ++i)
        {
            REQUIRE(proc.getProgramName(i).isNotEmpty());
            names.insert(proc.getProgramName(i));
        }
        REQUIRE((int) names.size() == Proc::NUM_PRESETS);
        REQUIRE(proc.getProgramName(Proc::NUM_PRESETS).isEmpty());
    }

    SECTION("preset 0 is the default state")
    {
        Proc proc;
        const auto& p = Proc::presets[0];
        REQUIRE(getParam(proc.apvts, "pattern")  == Catch::Approx((float) p.pattern));
        REQUIRE(getParam(proc.apvts, "length")   == Catch::Approx((float) p.length));
        REQUIRE(getParam(proc.apvts, "division") == Catch::Approx((float) p.division));
        REQUIRE(getParam(proc.apvts, "smooth")   == Catch::Approx(p.smoothMs).margin(0.01f));
        REQUIRE(getParam(proc.apvts, "mix")      == Catch::Approx(p.mix));
    }

    SECTION("every preset applies its values exactly and stays within range")
    {
        for (int i = 0; i < Proc::NUM_PRESETS; ++i)
        {
            Proc proc;
            proc.setCurrentProgram(i);
            const auto& p = Proc::presets[(size_t) i];
            INFO("preset " << p.name);
            REQUIRE(proc.getCurrentProgram() == i);
            REQUIRE(getParam(proc.apvts, "pattern")  == Catch::Approx((float) p.pattern));
            REQUIRE(getParam(proc.apvts, "length")   == Catch::Approx((float) p.length));
            REQUIRE(getParam(proc.apvts, "division") == Catch::Approx((float) p.division));
            REQUIRE(getParam(proc.apvts, "speed")    == Catch::Approx(p.speed).margin(0.001f));
            REQUIRE(getParam(proc.apvts, "curve")    == Catch::Approx(p.curve).margin(0.001f));
            REQUIRE(getParam(proc.apvts, "duty")     == Catch::Approx(p.duty).margin(0.001f));
            REQUIRE(getParam(proc.apvts, "smooth")   == Catch::Approx(p.smoothMs).margin(0.01f));
            REQUIRE(getParam(proc.apvts, "mix")      == Catch::Approx(p.mix).margin(0.001f));
        }
    }

    SECTION("every preset produces finite, bounded, non-silent output")
    {
        for (int i = 0; i < Proc::NUM_PRESETS; ++i)
        {
            Proc proc;
            juce::MidiBuffer midi;
            proc.setCurrentProgram(i);
            proc.prepareToPlay(48000.0, 512);
            INFO("preset " << Proc::presets[(size_t) i].name);
            float peak = 0.f;
            for (int n = 0; n < 200; ++n)
            {
                juce::AudioBuffer<float> buf(2, 512);
                fillWithSine(buf, 220.f, 48000.0, 0.9f);
                proc.processBlock(buf, midi);
                REQUIRE(allFinite(buf));
                REQUIRE(allBounded(buf, 1.f));
                peak = std::max(peak, buf.getMagnitude(0, 512));
            }
            REQUIRE(peak > 0.1f);
        }
    }

    SECTION("out-of-range program index is ignored")
    {
        Proc proc;
        proc.setCurrentProgram(3);
        proc.setCurrentProgram(Proc::NUM_PRESETS);
        proc.setCurrentProgram(-1);
        REQUIRE(proc.getCurrentProgram() == 3);
    }
}

// ── State management tests ────────────────────────────────────────────────────

TEST_CASE("LizardStutter - state management", "[lizard_stutter]")
{
    SECTION("getStateInformation / setStateInformation round-trip")
    {
        LizardStutterAudioProcessor proc;
        setParam(proc.apvts, "pattern",  3.f);
        setParam(proc.apvts, "length",   4.f);
        setParam(proc.apvts, "division", 3.f);
        setParam(proc.apvts, "curve",    2.f);
        setParam(proc.apvts, "duty",     0.3f);
        setParam(proc.apvts, "mix",      0.4f);

        juce::MemoryBlock stateData;
        proc.getStateInformation(stateData);
        REQUIRE(stateData.getSize() > 0);

        LizardStutterAudioProcessor restored;
        restored.setStateInformation(stateData.getData(), (int)stateData.getSize());
        for (const char* id : kParamIDs)
        {
            INFO("Checking parameter: " << id);
            REQUIRE(getParam(restored.apvts, id) == Catch::Approx(getParam(proc.apvts, id)).margin(0.001f));
        }
        REQUIRE(getParam(restored.apvts, "pattern") == Catch::Approx(3.f));
    }

    SECTION("the selected preset survives a save and reload")
    {
        LizardStutterAudioProcessor proc;
        proc.setCurrentProgram(9);
        juce::MemoryBlock stateData;
        proc.getStateInformation(stateData);
        LizardStutterAudioProcessor restored;
        restored.setStateInformation(stateData.getData(), (int)stateData.getSize());
        REQUIRE(restored.getCurrentProgram() == 9);
        REQUIRE(getParam(restored.apvts, "pattern") == Catch::Approx((float) LizardStutterAudioProcessor::presets[9].pattern));
    }

    SECTION("foreign state is ignored")
    {
        LizardStutterAudioProcessor proc;
        setParam(proc.apvts, "pattern", 2.f);
        juce::MemoryBlock junk;
        juce::AudioProcessor::copyXmlToBinary(juce::XmlElement("NOT_PARAMS"), junk);
        proc.setStateInformation(junk.getData(), (int)junk.getSize());
        REQUIRE(getParam(proc.apvts, "pattern") == Catch::Approx(2.f));
    }
}
