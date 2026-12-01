#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

class LizardStutterAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit LizardStutterAudioProcessorEditor (LizardStutterAudioProcessor&);
    ~LizardStutterAudioProcessorEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };
    struct Choice
    {
        juce::ComboBox box;
        juce::Label    label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> attach;
    };
    void addKnob (Knob& k, const juce::String& paramID, const juce::String& text);
    void addChoice (Choice& c, const juce::String& paramID, const juce::String& text);
    LizardStutterAudioProcessor& processor;
    juce::ComboBox presetBox;
    juce::Label    presetLabel;
    Choice pattern, length, division;
    Knob speed, curve, duty, smooth, mix;
    std::array<Choice*, 3> choices { &pattern, &length, &division };
    std::array<Knob*, 5> knobs { &speed, &curve, &duty, &smooth, &mix };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LizardStutterAudioProcessorEditor)
};
