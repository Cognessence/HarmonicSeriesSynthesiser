#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr double kTwoPi = juce::MathConstants<double>::twoPi;

    double midiNoteToFreq(int midiNote) noexcept
    {
        return 440.0 * std::pow(2.0, (static_cast<double>(midiNote) - 69.0) / 12.0);
    }

    int noteDivisionToDenominator(int divIndex) noexcept
    {
        // 0: 1/1, 1: 1/2, 2: 1/4, 3: 1/8, 4: 1/16, 5: 1/8T
        switch (divIndex)
        {
            case 0:  return 1;
            case 1:  return 2;
            case 2:  return 4;
            case 3:  return 8;
            case 4:  return 16;
            case 5:  return 12; // triplet eighth feel
            default: return 4;
        }
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout HarmonicSeriesSynthesiserAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    // Harmonic Mapping
    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID("rootNote", 1), "Root Key", 12, 84, 48)); // 48 = C3

    params.push_back(std::make_unique<juce::AudioParameterInt>(
        juce::ParameterID("belowMode", 1), "Below Root", 0, 1, 0)); // 0 = Clamp (1:1), 1 = Subharmonic (1/(1+|n|))

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("harmonicTilt", 1), "Harmonic Tilt",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 0.65f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("glideTime", 1), "Harmonic Glide",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.001f, 0.45f), 0.04f));

    // Oscillators
    const juce::StringArray waveChoices { "Saw", "Pulse", "Triangle", "Sine" };
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("osc1Wave", 1), "Osc 1 Wave", waveChoices, 0));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("osc2Wave", 1), "Osc 2 Wave", waveChoices, 2));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("osc2HarmonicMult", 1), "Osc 2 Harmonic",
        juce::NormalisableRange<float>(0.5f, 8.0f, 0.01f, 0.5f), 1.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("osc2FineCents", 1), "Osc 2 Detune",
        juce::NormalisableRange<float>(-50.0f, 50.0f, 0.1f), 6.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("oscMix", 1), "Osc Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.45f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("pulseWidth", 1), "Pulse Width",
        juce::NormalisableRange<float>(0.08f, 0.92f, 0.01f), 0.5f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("subLevel", 1), "Sub Level",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.35f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("driftAmount", 1), "Analog Drift",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f));

    // Filter
    const juce::StringArray filterTypes { "Lowpass", "Bandpass", "Highpass" };
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("filterType", 1), "Filter Mode", filterTypes, 0));

    const juce::StringArray filterSlopes { "12 dB", "24 dB" };
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("filterSlope", 1), "Filter Slope", filterSlopes, 1));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("cutoffHz", 1), "Cutoff",
        juce::NormalisableRange<float>(30.0f, 18000.0f, 1.0f, 0.28f), 4200.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("resonance", 1), "Resonance",
        juce::NormalisableRange<float>(0.1f, 0.92f, 0.01f), 0.28f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("filterEnvAmt", 1), "Env Depth",
        juce::NormalisableRange<float>(-1.0f, 1.0f, 0.01f), 0.35f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("keyTrack", 1), "Key Track",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.5f));

    // Envelopes
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("ampAttack", 1), "Amp Attack",
        juce::NormalisableRange<float>(0.001f, 3.0f, 0.001f, 0.35f), 0.01f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("ampDecay", 1), "Amp Decay",
        juce::NormalisableRange<float>(0.01f, 4.0f, 0.001f, 0.35f), 0.25f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("ampSustain", 1), "Amp Sustain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.75f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("ampRelease", 1), "Amp Release",
        juce::NormalisableRange<float>(0.005f, 5.0f, 0.001f, 0.35f), 0.35f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("fltAttack", 1), "Flt Attack",
        juce::NormalisableRange<float>(0.001f, 3.0f, 0.001f, 0.35f), 0.015f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("fltDecay", 1), "Flt Decay",
        juce::NormalisableRange<float>(0.01f, 4.0f, 0.001f, 0.35f), 0.45f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("fltSustain", 1), "Flt Sustain",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.35f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("fltRelease", 1), "Flt Release",
        juce::NormalisableRange<float>(0.005f, 5.0f, 0.001f, 0.35f), 0.4f));

    // LFO
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID("lfoSync", 1), "LFO Tempo Sync", false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("lfoRateHz", 1), "LFO Rate",
        juce::NormalisableRange<float>(0.05f, 25.0f, 0.01f, 0.4f), 3.5f));

    const juce::StringArray syncDivs { "1/1", "1/2", "1/4", "1/8", "1/16", "1/8T" };
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("lfoSyncDiv", 1), "LFO Division", syncDivs, 3));

    const juce::StringArray lfoTargets { "Cutoff", "PWM", "Pitch", "Tilt" };
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID("lfoDest", 1), "LFO Target", lfoTargets, 0));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("lfoDepth", 1), "LFO Depth",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.15f));

    // Stereo Width, Delay & Output
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("stereoWidth", 1), "Stereo Width",
        juce::NormalisableRange<float>(0.0f, 1.5f, 0.01f), 1.0f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("delayMix", 1), "Delay Mix",
        juce::NormalisableRange<float>(0.0f, 0.8f, 0.01f), 0.18f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("delayFeedback", 1), "Delay Feedback",
        juce::NormalisableRange<float>(0.0f, 0.85f, 0.01f), 0.35f));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID("masterGain", 1), "Output Gain",
        juce::NormalisableRange<float>(-24.0f, 6.0f, 0.1f), -3.0f));

    return { params.begin(), params.end() };
}

HarmonicSeriesSynthesiserAudioProcessor::HarmonicSeriesSynthesiserAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Parameters", createParameterLayout())
{
}

void HarmonicSeriesSynthesiserAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = currentSampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(juce::jmax(1, samplesPerBlock));
    spec.numChannels = 1;

    filterStage1.prepare(spec);
    filterStage2.prepare(spec);
    filterStage1.reset();
    filterStage2.reset();

    ampEnv.setSampleRate(currentSampleRate);
    filterEnv.setSampleRate(currentSampleRate);

    const int maxDelaySamples = static_cast<int>(currentSampleRate * 2.0) + 8;
    delayBufferL.assign(static_cast<size_t>(maxDelaySamples), 0.0f);
    delayBufferR.assign(static_cast<size_t>(maxDelaySamples), 0.0f);
    delayWriteIndex = 0;

    smoothedCutoff.reset(currentSampleRate, 0.02);
    smoothedResonance.reset(currentSampleRate, 0.02);
    smoothedMasterGain.reset(currentSampleRate, 0.02);

    smoothedCutoff.setCurrentAndTargetValue(*apvts.getRawParameterValue("cutoffHz"));
    smoothedResonance.setCurrentAndTargetValue(*apvts.getRawParameterValue("resonance"));
    smoothedMasterGain.setCurrentAndTargetValue(
        juce::Decibels::decibelsToGain(apvts.getRawParameterValue("masterGain")->load()));
}

void HarmonicSeriesSynthesiserAudioProcessor::releaseResources()
{
    delayBufferL.clear();
    delayBufferR.clear();
}

bool HarmonicSeriesSynthesiserAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

double HarmonicSeriesSynthesiserAudioProcessor::renderPolyBlep(double t, double dt) const noexcept
{
    if (dt <= 0.0)
        return 0.0;

    if (t < dt)
    {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt)
    {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

double HarmonicSeriesSynthesiserAudioProcessor::renderWave(double phase, double phaseInc, int waveType, double pw) const noexcept
{
    const double t = phase / kTwoPi; // [0, 1)
    const double dt = juce::jlimit(1e-6, 0.49, phaseInc / kTwoPi);

    switch (waveType)
    {
        case 0: // Sawtooth with PolyBLEP
        {
            double saw = 2.0 * t - 1.0;
            saw -= renderPolyBlep(t, dt);
            return saw;
        }
        case 1: // Pulse / PWM with PolyBLEP
        {
            const double clampedPw = juce::jlimit(0.05, 0.95, pw);
            double square = (t < clampedPw) ? 1.0 : -1.0;
            square += renderPolyBlep(t, dt);
            double t2 = t - clampedPw;
            if (t2 < 0.0)
                t2 += 1.0;
            square -= renderPolyBlep(t2, dt);
            return square;
        }
        case 2: // Triangle
        {
            return 1.0 - 4.0 * std::abs(t - 0.5);
        }
        case 3: // Sine
        default:
        {
            return std::sin(phase);
        }
    }
}

void HarmonicSeriesSynthesiserAudioProcessor::updateFilterCoefficients(
    double cutoffHz, double resonance, int filterType, int slopeIndex)
{
    const double clampedCutoff = juce::jlimit(20.0, currentSampleRate * 0.45, cutoffHz);
    const double q = juce::jlimit(0.5, 12.0, 0.5 + resonance * 9.5);

    juce::dsp::StateVariableTPTFilterType svfType = juce::dsp::StateVariableTPTFilterType::lowpass;
    if (filterType == 1)
        svfType = juce::dsp::StateVariableTPTFilterType::bandpass;
    else if (filterType == 2)
        svfType = juce::dsp::StateVariableTPTFilterType::highpass;

    filterStage1.setType(svfType);
    filterStage1.setCutoffFrequency(static_cast<float>(clampedCutoff));
    filterStage1.setResonance(static_cast<float>(q));

    if (slopeIndex == 1) // 24 dB/oct
    {
        filterStage2.setType(svfType);
        filterStage2.setCutoffFrequency(static_cast<float>(clampedCutoff));
        filterStage2.setResonance(static_cast<float>(q * 0.85));
    }
}

void HarmonicSeriesSynthesiserAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    auto* leftOut = buffer.getWritePointer(0);
    auto* rightOut = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    buffer.clear();

    if (auto* playHead = getPlayHead())
    {
        if (const auto pos = playHead->getPosition())
        {
            if (pos->getBpm().hasValue() && *pos->getBpm() > 20.0)
                hostBpm = *pos->getBpm();
        }
    }

    const int rootNote = static_cast<int>(std::round(apvts.getRawParameterValue("rootNote")->load()));
    const int belowMode = static_cast<int>(std::round(apvts.getRawParameterValue("belowMode")->load()));
    const double harmonicTilt = static_cast<double>(apvts.getRawParameterValue("harmonicTilt")->load());
    const double glideTime = static_cast<double>(apvts.getRawParameterValue("glideTime")->load());

    const int osc1Wave = static_cast<int>(std::round(apvts.getRawParameterValue("osc1Wave")->load()));
    const int osc2Wave = static_cast<int>(std::round(apvts.getRawParameterValue("osc2Wave")->load()));
    const double osc2HarmMult = static_cast<double>(apvts.getRawParameterValue("osc2HarmonicMult")->load());
    const double osc2DetuneCents = static_cast<double>(apvts.getRawParameterValue("osc2FineCents")->load());
    const double oscMix = static_cast<double>(apvts.getRawParameterValue("oscMix")->load());
    const double basePw = static_cast<double>(apvts.getRawParameterValue("pulseWidth")->load());
    const double subLevel = static_cast<double>(apvts.getRawParameterValue("subLevel")->load());
    const double driftAmount = static_cast<double>(apvts.getRawParameterValue("driftAmount")->load());

    const int filterType = static_cast<int>(std::round(apvts.getRawParameterValue("filterType")->load()));
    const int filterSlope = static_cast<int>(std::round(apvts.getRawParameterValue("filterSlope")->load()));
    const float baseCutoff = apvts.getRawParameterValue("cutoffHz")->load();
    const float resonance = apvts.getRawParameterValue("resonance")->load();
    const double filterEnvAmt = static_cast<double>(apvts.getRawParameterValue("filterEnvAmt")->load());
    const double keyTrack = static_cast<double>(apvts.getRawParameterValue("keyTrack")->load());

    const bool lfoSync = apvts.getRawParameterValue("lfoSync")->load() > 0.5f;
    const double lfoRateHz = static_cast<double>(apvts.getRawParameterValue("lfoRateHz")->load());
    const int lfoSyncDiv = static_cast<int>(std::round(apvts.getRawParameterValue("lfoSyncDiv")->load()));
    const int lfoDest = static_cast<int>(std::round(apvts.getRawParameterValue("lfoDest")->load()));
    const double lfoDepth = static_cast<double>(apvts.getRawParameterValue("lfoDepth")->load());

    const double stereoWidth = static_cast<double>(apvts.getRawParameterValue("stereoWidth")->load());
    const double delayMix = static_cast<double>(apvts.getRawParameterValue("delayMix")->load());
    const double delayFeedback = static_cast<double>(apvts.getRawParameterValue("delayFeedback")->load());
    const float masterGainLinear = juce::Decibels::decibelsToGain(apvts.getRawParameterValue("masterGain")->load());

    ampEnv.setParameters({
        apvts.getRawParameterValue("ampAttack")->load(),
        apvts.getRawParameterValue("ampDecay")->load(),
        apvts.getRawParameterValue("ampSustain")->load(),
        apvts.getRawParameterValue("ampRelease")->load()
    });

    filterEnv.setParameters({
        apvts.getRawParameterValue("fltAttack")->load(),
        apvts.getRawParameterValue("fltDecay")->load(),
        apvts.getRawParameterValue("fltSustain")->load(),
        apvts.getRawParameterValue("fltRelease")->load()
    });

    smoothedCutoff.setTargetValue(baseCutoff);
    smoothedResonance.setTargetValue(resonance);
    smoothedMasterGain.setTargetValue(masterGainLinear);

    const double rootFreq = midiNoteToFreq(rootNote);
    const double effectiveLfoHz = lfoSync
        ? (hostBpm / 60.0) * (4.0 / static_cast<double>(noteDivisionToDenominator(lfoSyncDiv)))
        : lfoRateHz;
    const double lfoInc = (kTwoPi * effectiveLfoHz) / currentSampleRate;

    const double glideCoeff = (glideTime <= 0.0005)
        ? 1.0
        : 1.0 - std::exp(-1.0 / (glideTime * currentSampleRate));

    auto computeHarmonicIndexAndTilt = [&](int noteNumber) -> std::pair<double, double>
    {
        const int delta = noteNumber - rootNote;
        double hIndex = 1.0;
        if (delta >= 0)
        {
            hIndex = static_cast<double>(delta + 1);
        }
        else if (belowMode == 1)
        {
            // Subharmonic fold below root: 1 / (1 + |delta|)
            hIndex = 1.0 / static_cast<double>(1 - delta);
        }
        else
        {
            // Clamp at fundamental (1:1)
            hIndex = 1.0;
        }

        // Perceptual volume balance: attenuate higher harmonics smoothly
        const double effectiveOrder = juce::jmax(1.0, hIndex);
        const double tilt = 1.0 / std::pow(effectiveOrder, harmonicTilt);
        return { hIndex, tilt };
    };

    int midiIndex = 0;
    auto midiIterator = midiMessages.cbegin();

    const int delaySize = static_cast<int>(delayBufferL.size());
    const int delaySamplesOffset = juce::jlimit(1, juce::jmax(1, delaySize - 2),
        static_cast<int>(currentSampleRate * 0.375)); // 375 ms stereo echo

    for (int sample = 0; sample < numSamples; ++sample)
    {
        while (midiIterator != midiMessages.cend() && (*midiIterator).samplePosition <= sample)
        {
            const auto msg = (*midiIterator).getMessage();
            if (msg.isNoteOn() && msg.getVelocity() > 0)
            {
                const bool wasSilent = !ampEnv.isActive();
                activeNote = msg.getNoteNumber();
                noteVelocity = msg.getFloatVelocity();

                const auto [hIdx, tiltGain] = computeHarmonicIndexAndTilt(activeNote);
                targetHarmonicIndex = hIdx;
                targetTiltGain = tiltGain;

                if (wasSilent || glideTime <= 0.001)
                {
                    currentHarmonicIndex = targetHarmonicIndex;
                    currentTiltGain = targetTiltGain;
                }

                ampEnv.noteOn();
                filterEnv.noteOn();
            }
            else if (msg.isNoteOff() && msg.getNoteNumber() == activeNote)
            {
                ampEnv.noteOff();
                filterEnv.noteOff();
                activeNote = -1;
            }
            ++midiIterator;
        }
        ++midiIndex;

        currentHarmonicIndex += (targetHarmonicIndex - currentHarmonicIndex) * glideCoeff;
        currentTiltGain += (targetTiltGain - currentTiltGain) * 0.005;

        // LFO & subtle analog micro-drift
        lfoPhase += lfoInc;
        if (lfoPhase >= kTwoPi)
            lfoPhase -= kTwoPi;
        const double lfoVal = std::sin(lfoPhase) * lfoDepth;

        driftPhase += (kTwoPi * 0.17) / currentSampleRate;
        if (driftPhase >= kTwoPi)
            driftPhase -= kTwoPi;
        const double driftNorm = std::sin(driftPhase) * driftAmount;

        const double pitchLfoSemitones = (lfoDest == 2) ? (lfoVal * 12.0) : 0.0;
        const double pitchRatio = std::pow(2.0, (pitchLfoSemitones + driftNorm * 0.08) / 12.0);
        const double fundamentalFreq = rootFreq * currentHarmonicIndex * pitchRatio;

        const double pw = juce::jlimit(0.08, 0.92, basePw + ((lfoDest == 1) ? lfoVal * 0.35 : 0.0));
        const double osc2Ratio = osc2HarmMult * std::pow(2.0, (osc2DetuneCents + driftNorm * 4.0) / 1200.0);

        const double inc1 = (kTwoPi * fundamentalFreq) / currentSampleRate;
        const double inc2 = (kTwoPi * fundamentalFreq * osc2Ratio) / currentSampleRate;
        const double incSub = (kTwoPi * (fundamentalFreq * 0.5)) / currentSampleRate;

        osc1Phase += inc1;
        if (osc1Phase >= kTwoPi)
            osc1Phase -= kTwoPi;

        osc2Phase += inc2;
        if (osc2Phase >= kTwoPi)
            osc2Phase -= kTwoPi;

        subPhase += incSub;
        if (subPhase >= kTwoPi)
            subPhase -= kTwoPi;

        const double s1 = renderWave(osc1Phase, inc1, osc1Wave, pw);
        const double s2 = renderWave(osc2Phase, inc2, osc2Wave, pw);
        const double sub = std::sin(subPhase) * subLevel;

        const double effectiveTilt = juce::jlimit(0.05, 2.0,
            currentTiltGain + ((lfoDest == 3) ? lfoVal * 0.35 : 0.0));

        const float ampVal = ampEnv.getNextSample();
        const float fltVal = filterEnv.getNextSample();

        double voiceSample = ((1.0 - oscMix) * s1 + oscMix * s2 + sub * 0.5)
                           * effectiveTilt
                           * static_cast<double>(noteVelocity)
                           * static_cast<double>(ampVal)
                           * 0.35;

        const float curCutoff = smoothedCutoff.getNextValue();
        const float curRes = smoothedResonance.getNextValue();
        const float curMaster = smoothedMasterGain.getNextValue();

        const double keyTrackOctaves = keyTrack * std::log2(juce::jmax(1.0, currentHarmonicIndex));
        const double lfoCutoffFactor = (lfoDest == 0) ? std::pow(2.0, lfoVal * 2.5) : 1.0;
        const double envCutoffFactor = std::pow(2.0, filterEnvAmt * static_cast<double>(fltVal) * 3.5);
        const double modCutoff = static_cast<double>(curCutoff)
                               * std::pow(2.0, keyTrackOctaves)
                               * envCutoffFactor
                               * lfoCutoffFactor;

        updateFilterCoefficients(modCutoff, static_cast<double>(curRes), filterType, filterSlope);

        float filtered = filterStage1.processSample(0, static_cast<float>(voiceSample));
        if (filterSlope == 1)
            filtered = filterStage2.processSample(0, filtered);

        // Subtle stereo spread from oscillator difference
        const double stereoDiff = ((1.0 - oscMix) * s1 - oscMix * s2)
                                  * effectiveTilt
                                  * static_cast<double>(noteVelocity)
                                  * static_cast<double>(ampVal)
                                  * 0.12 * stereoWidth;

        float dryL = static_cast<float>(static_cast<double>(filtered) + stereoDiff);
        float dryR = static_cast<float>(static_cast<double>(filtered) - stereoDiff);

        // Stereo cross-delay
        const int readIdx = (delayWriteIndex - delaySamplesOffset + delaySize) % delaySize;
        const float delayedL = delayBufferL[static_cast<size_t>(readIdx)];
        const float delayedR = delayBufferR[static_cast<size_t>(readIdx)];

        delayBufferL[static_cast<size_t>(delayWriteIndex)] =
            std::tanh(dryL + delayedR * static_cast<float>(delayFeedback));
        delayBufferR[static_cast<size_t>(delayWriteIndex)] =
            std::tanh(dryR + delayedL * static_cast<float>(delayFeedback));

        delayWriteIndex = (delayWriteIndex + 1) % delaySize;

        const float wetMix = static_cast<float>(delayMix);
        const float outL = std::tanh((dryL * (1.0f - wetMix * 0.5f) + delayedL * wetMix) * curMaster);
        const float outR = std::tanh((dryR * (1.0f - wetMix * 0.5f) + delayedR * wetMix) * curMaster);

        leftOut[sample] = outL;
        if (rightOut != nullptr)
            rightOut[sample] = outR;
    }
}

juce::AudioProcessorEditor* HarmonicSeriesSynthesiserAudioProcessor::createEditor()
{
    return new HarmonicSeriesSynthesiserAudioProcessorEditor(*this);
}

void HarmonicSeriesSynthesiserAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void HarmonicSeriesSynthesiserAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState != nullptr && xmlState->hasTagName(apvts.state.getType()))
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HarmonicSeriesSynthesiserAudioProcessor();
}
