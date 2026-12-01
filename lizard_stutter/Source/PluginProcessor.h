#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/StutterEngine.h"

class LizardStutterAudioProcessor : public juce::AudioProcessor
{
public:
    LizardStutterAudioProcessor();
    ~LizardStutterAudioProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "LizardStutter"; }
    bool acceptsMidi()  const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    struct Preset
    {
        const char* name;
        int   pattern;    // 0 Off, 1 Stutter, 2 Half Speed, 3 Tape Stop, 4 Reverse, 5 Gate
        int   length;     // 0 1/16, 1 1/8, 2 1/4, 3 1/2, 4 1 bar
        int   division;   // 0 1/4, 1 1/8, 2 1/16, 3 1/32, 4 1/64
        float speed;      // 0.25-0.95
        float curve;      // 0.3-3
        float duty;       // 0.05-0.95
        float smoothMs;   // 0-20
        float mix;        // 0-1
    };

    static constexpr int NUM_PRESETS = 16;
    static const std::array<Preset, NUM_PRESETS> presets;

    int  getNumPrograms()                             override { return NUM_PRESETS; }
    int  getCurrentProgram()                          override { return currentPreset; }
    void setCurrentProgram (int index)                override;
    const juce::String getProgramName (int index)     override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    lizard::StutterParams paramsFromState() const;
    void render (juce::AudioBuffer<float>& buffer, int start, int num);

    lizard::StutterEngine engine;
    int currentPreset = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LizardStutterAudioProcessor)
};
