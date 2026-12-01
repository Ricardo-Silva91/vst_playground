#include "PluginProcessor.h"
#include "PluginEditor.h"

using APVTS = juce::AudioProcessorValueTreeState;

namespace pid
{
    static constexpr auto pattern  = "pattern";
    static constexpr auto length   = "length";
    static constexpr auto division = "division";
    static constexpr auto speed    = "speed";
    static constexpr auto curve    = "curve";
    static constexpr auto duty     = "duty";
    static constexpr auto smooth   = "smooth";
    static constexpr auto mix      = "mix";
}

APVTS::ParameterLayout LizardStutterAudioProcessor::createLayout()
{
    using F = juce::AudioParameterFloat;
    using C = juce::AudioParameterChoice;
    using R = juce::NormalisableRange<float>;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    R curveRange { 0.3f, 3.0f, 0.01f };
    curveRange.setSkewForCentre (1.0f);

    params.push_back (std::make_unique<C> (juce::ParameterID { pid::pattern, 1 }, "Pattern",
        juce::StringArray { "Off", "Stutter", "Half Speed", "Tape Stop", "Reverse", "Gate" }, 0));
    params.push_back (std::make_unique<C> (juce::ParameterID { pid::length, 1 }, "Length",
        juce::StringArray { "1/16", "1/8", "1/4", "1/2", "1 bar" }, 2));
    params.push_back (std::make_unique<C> (juce::ParameterID { pid::division, 1 }, "Division",
        juce::StringArray { "1/4", "1/8", "1/16", "1/32", "1/64" }, 2));
    params.push_back (std::make_unique<F> (juce::ParameterID { pid::speed, 1 },  "Speed",  R { 0.25f, 0.95f, 0.01f }, 0.5f));
    params.push_back (std::make_unique<F> (juce::ParameterID { pid::curve, 1 },  "Curve",  curveRange, 1.0f));
    params.push_back (std::make_unique<F> (juce::ParameterID { pid::duty, 1 },   "Duty",   R { 0.05f, 0.95f, 0.01f }, 0.5f));
    params.push_back (std::make_unique<F> (juce::ParameterID { pid::smooth, 1 }, "Smooth", R { 0.0f, 20.0f, 0.1f }, 3.0f));
    params.push_back (std::make_unique<F> (juce::ParameterID { pid::mix, 1 },    "Mix",    R { 0.0f, 1.0f, 0.001f }, 1.0f));
    return { params.begin(), params.end() };
}

LizardStutterAudioProcessor::LizardStutterAudioProcessor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{}

lizard::StutterParams LizardStutterAudioProcessor::paramsFromState() const
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    lizard::StutterParams p;
    p.pattern     = (int) get (pid::pattern);
    p.lengthIdx   = (int) get (pid::length);
    p.divisionIdx = (int) get (pid::division);
    p.speed       = get (pid::speed);
    p.curve       = get (pid::curve);
    p.duty        = get (pid::duty);
    p.smoothMs    = get (pid::smooth);
    p.mix         = get (pid::mix);
    return p;
}

void LizardStutterAudioProcessor::prepareToPlay (double sampleRate, int)
{
    engine.setParams (paramsFromState());
    engine.prepare (sampleRate, getTotalNumOutputChannels());
}

bool LizardStutterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void LizardStutterAudioProcessor::render (juce::AudioBuffer<float>& buffer, int start, int num)
{
    float* ch[lizard::StutterEngine::kMaxChannels] {};
    const int nc = juce::jmin (buffer.getNumChannels(), lizard::StutterEngine::kMaxChannels);
    for (int c = 0; c < nc; ++c) ch[c] = buffer.getWritePointer (c, start);
    engine.process (ch, nc, num);
}

void LizardStutterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamp = buffer.getNumSamples();

    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            bpm = pos->getBpm().orFallback (120.0);
            if (auto q = pos->getPpqPosition()) { ppq = *q; playing = pos->getIsPlaying(); }
        }

    engine.setParams (paramsFromState());
    engine.setTransport (bpm, playing, ppq);

    // Split the block at each note so triggers are sample-accurate.
    int done = 0;
    for (const auto m : midi)
    {
        const int at = juce::jlimit (0, numSamp, m.samplePosition);
        if (at > done) { render (buffer, done, at - done); done = at; }
        const auto msg = m.getMessage();
        if (msg.isNoteOn())       engine.noteOn  (msg.getNoteNumber());
        else if (msg.isNoteOff()) engine.noteOff (msg.getNoteNumber());
    }
    if (done < numSamp) render (buffer, done, numSamp - done);
}

juce::AudioProcessorEditor* LizardStutterAudioProcessor::createEditor()
{
    return new LizardStutterAudioProcessorEditor (*this);
}

void LizardStutterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void LizardStutterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LizardStutterAudioProcessor();
}
