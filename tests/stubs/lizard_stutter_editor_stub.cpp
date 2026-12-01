#include "PluginEditor.h"

LizardStutterAudioProcessorEditor::LizardStutterAudioProcessorEditor(LizardStutterAudioProcessor& p)
    : juce::AudioProcessorEditor(&p), processor(p)
{
    setSize(300, 200);
}

void LizardStutterAudioProcessorEditor::paint(juce::Graphics& g) { g.fillAll(juce::Colours::black); }
void LizardStutterAudioProcessorEditor::resized() {}
void LizardStutterAudioProcessorEditor::addKnob(Knob&, const juce::String&, const juce::String&) {}
void LizardStutterAudioProcessorEditor::addChoice(Choice&, const juce::String&, const juce::String&) {}
