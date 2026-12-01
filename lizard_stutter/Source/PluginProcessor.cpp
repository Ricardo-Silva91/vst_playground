#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SharedProcessorUtils.h"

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

// Factory presets. Most are deliberately off the beaten track: tiny cycles turn
// the buffer effects into granular, pitched and tremolo textures, and partial
// Mix layers the mangled copy under the dry signal. Times quoted at 120 BPM.
const std::array<LizardStutterAudioProcessor::Preset, LizardStutterAudioProcessor::NUM_PRESETS>
LizardStutterAudioProcessor::presets =
{{
    //  name                   pat len div  speed  curve  duty   smooth mix
    {  "Init",                  0,  2,  2,  0.50f, 1.00f, 0.50f,  3.0f, 1.00f },
    //  ── Stutter: loops so short they become tones and clouds ─────────────
    {  "Machine Gun Downbeat",  1,  4,  3,  0.50f, 1.00f, 0.50f,  0.5f, 1.00f },  // first 1/32 of the bar, 64 times
    {  "Buzz Saw",              1,  2,  4,  0.50f, 1.00f, 0.50f,  0.0f, 1.00f },  // 31 ms loop: a hard 32 Hz drone
    {  "Grain Cloud",           1,  1,  4,  0.50f, 1.00f, 0.50f, 20.0f, 0.60f },  // triangle-windowed grains under the dry
    //  ── Half Speed: delay sawtooths that detune and drop octaves ─────────
    {  "Detune Shimmer",        2,  0,  2,  0.95f, 1.00f, 0.50f,  4.0f, 0.50f },  // -0.9 st grains every 1/16, chorus-like
    {  "Sub Ghost",             2,  1,  2,  0.50f, 1.00f, 0.50f,  6.0f, 0.45f },  // octave-down shadow on every 1/8
    {  "Basement",              2,  0,  2,  0.25f, 1.00f, 0.50f,  8.0f, 1.00f },  // -24 st, each 1/16 stretched from its first 31 ms
    //  ── Tape Stop: from dive bombs to slow power-downs ───────────────────
    {  "Laser Zaps",            3,  0,  2,  0.50f, 3.00f, 0.50f,  2.0f, 1.00f },  // every 1/16 brakes hard and early
    {  "Rubber Band",           3,  1,  2,  0.50f, 0.30f, 0.50f,  3.0f, 0.70f },  // holds speed, then whips down at each 1/8
    {  "Power Down",            3,  4,  2,  0.50f, 2.20f, 0.50f, 10.0f, 1.00f },  // the whole bar sags to a halt
    //  ── Reverse: backwards layers and scrubbing ──────────────────────────
    {  "Backmask Halo",         4,  4,  2,  0.50f, 1.00f, 0.50f, 20.0f, 0.40f },  // the previous bar, backwards, under the dry
    {  "Tape Scrub",            4,  0,  2,  0.50f, 1.00f, 0.50f,  6.0f, 1.00f },  // 1/16 back-and-forth chatter
    {  "Inside Out",            4,  3,  2,  0.50f, 1.00f, 0.50f, 12.0f, 1.00f },  // half bars, played backwards
    //  ── Gate: from stipple to tremolo ────────────────────────────────────
    {  "Morse Code",            5,  2,  4,  0.50f, 1.00f, 0.12f,  0.3f, 1.00f },  // 4 ms blips on a 1/64 grid
    {  "Helicopter",            5,  2,  3,  0.50f, 1.00f, 0.50f, 15.0f, 1.00f },  // fully rounded 1/32 chop, a 16 Hz flutter
    {  "Pulse Accent",          5,  2,  1,  0.50f, 1.00f, 0.08f,  2.0f, 0.55f },  // dry ducked, with a punch on every 1/8
}};

void LizardStutterAudioProcessor::setCurrentProgram (int index)
{
    if (index < 0 || index >= NUM_PRESETS) return;
    currentPreset = index;
    const auto& p = presets[(size_t) index];
    SharedProcessorUtils::applyParam (apvts, pid::pattern,  (float) p.pattern);
    SharedProcessorUtils::applyParam (apvts, pid::length,   (float) p.length);
    SharedProcessorUtils::applyParam (apvts, pid::division, (float) p.division);
    SharedProcessorUtils::applyParam (apvts, pid::speed,    p.speed);
    SharedProcessorUtils::applyParam (apvts, pid::curve,    p.curve);
    SharedProcessorUtils::applyParam (apvts, pid::duty,     p.duty);
    SharedProcessorUtils::applyParam (apvts, pid::smooth,   p.smoothMs);
    SharedProcessorUtils::applyParam (apvts, pid::mix,      p.mix);
}

const juce::String LizardStutterAudioProcessor::getProgramName (int index)
{
    if (index < 0 || index >= NUM_PRESETS) return {};
    return presets[(size_t) index].name;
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
    SharedProcessorUtils::saveState (*this, apvts, destData, currentPreset);
}

void LizardStutterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    SharedProcessorUtils::loadState (*this, apvts, data, sizeInBytes, &currentPreset);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LizardStutterAudioProcessor();
}
