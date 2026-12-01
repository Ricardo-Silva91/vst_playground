#include "PluginEditor.h"

LizardStutterAudioProcessorEditor::LizardStutterAudioProcessorEditor (LizardStutterAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    addChoice (pattern,  "pattern",  "Pattern");
    addChoice (length,   "length",   "Length");
    addChoice (division, "division", "Division");
    addKnob (speed,  "speed",  "Speed");
    addKnob (curve,  "curve",  "Stop Curve");
    addKnob (duty,   "duty",   "Gate Duty");
    addKnob (smooth, "smooth", "Smooth ms");
    addKnob (mix,    "mix",    "Mix");

    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);
    presetBox.setSelectedId (processor.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { processor.setCurrentProgram (presetBox.getSelectedId() - 1); };
    addAndMakeVisible (presetBox);
    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setJustificationType (juce::Justification::centredRight);
    presetLabel.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (presetLabel);

    setSize (560, 340);
}

void LizardStutterAudioProcessorEditor::addKnob (Knob& k, const juce::String& paramID, const juce::String& text)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    addAndMakeVisible (k.slider);
    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (k.label);
    k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, paramID, k.slider);
}

void LizardStutterAudioProcessorEditor::addChoice (Choice& c, const juce::String& paramID, const juce::String& text)
{
    if (auto* param = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (paramID)))
        c.box.addItemList (param->choices, 1);
    addAndMakeVisible (c.box);
    c.label.setText (text, juce::dontSendNotification);
    c.label.setJustificationType (juce::Justification::centred);
    c.label.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    addAndMakeVisible (c.label);
    c.attach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (processor.apvts, paramID, c.box);
}

void LizardStutterAudioProcessorEditor::paint (juce::Graphics& g)
{
    juce::ColourGradient grad (juce::Colour (0xff20232a), 0, 0,
                               juce::Colour (0xff11131a), 0, (float) getHeight(), false);
    g.setGradientFill (grad);
    g.fillAll();
    g.setColour (juce::Colour (0xff8bd450));
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("LIZARD  ·  STUTTER", getLocalBounds().removeFromTop (34),
                juce::Justification::centred);
    g.setColour (juce::Colours::grey);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("MIDI notes 60-64: Stutter / Half Speed / Tape Stop / Reverse / Gate",
                getLocalBounds().removeFromBottom (22), juce::Justification::centred);
}

void LizardStutterAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (10);
    area.removeFromTop (30);
    area.removeFromBottom (16);

    auto presetRow = area.removeFromTop (26).withSizeKeepingCentre (300, 26);
    presetLabel.setBounds (presetRow.removeFromLeft (70));
    presetBox.setBounds (presetRow.withTrimmedLeft (8));
    area.removeFromTop (10);

    auto top = area.removeFromTop (52);
    const int cw = top.getWidth() / (int) choices.size();
    for (auto* c : choices)
    {
        auto cell = top.removeFromLeft (cw).reduced (8, 0);
        c->label.setBounds (cell.removeFromTop (18));
        c->box.setBounds (cell.removeFromTop (26));
    }

    area.removeFromTop (8);
    const int kw = area.getWidth() / (int) knobs.size();
    for (auto* k : knobs)
    {
        auto cell = area.removeFromLeft (kw);
        k->label.setBounds (cell.removeFromTop (16));
        k->slider.setBounds (cell.reduced (4));
    }
}
