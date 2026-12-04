#include <JuceHeader.h>
#include <cmath>

class HarmonicSeriesSynthAudioProcessor : public juce::AudioProcessor
{
public:
    HarmonicSeriesSynthAudioProcessor()
        : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}

    void prepareToPlay(double sampleRate, int /*samplesPerBlock*/) override
    {
        currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    }

    void releaseResources() override {}

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
    }

    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override
    {
        juce::ScopedNoDenormals noDenormals;
        buffer.clear();

        for (const auto metadata : midiMessages)
        {
            const auto msg = metadata.getMessage();
            if (msg.isNoteOn() && msg.getVelocity() > 0)
            {
                activeNote = msg.getNoteNumber();
                velocityGain = msg.getFloatVelocity();
                const int step = juce::jmax(0, activeNote - rootMidiNote);
                const int harmonicNumber = step + 1;
                targetFreq = rootFreqHz * static_cast<double>(harmonicNumber);
                tiltGain = 1.0 / std::pow(static_cast<double>(harmonicNumber), harmonicTilt);
            }
            else if (msg.isNoteOff() && msg.getNoteNumber() == activeNote)
            {
                activeNote = -1;
            }
        }

        if (activeNote < 0)
            return;

        const int numSamples = buffer.getNumSamples();
        auto* left = buffer.getWritePointer(0);
        auto* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;

        for (int i = 0; i < numSamples; ++i)
        {
            currentFreq += (targetFreq - currentFreq) * 0.002;
            const double phaseInc = (juce::MathConstants<double>::twoPi * currentFreq) / currentSampleRate;
            phase += phaseInc;
            if (phase >= juce::MathConstants<double>::twoPi)
                phase -= juce::MathConstants<double>::twoPi;

            // Rich saw-like harmonic blend feeding into your filter/envelope chain
            const float sampleOut = static_cast<float>(std::sin(phase) * 0.6 + std::sin(phase * 2.0) * 0.25)
                                    * static_cast<float>(tiltGain * velocityGain * 0.25);
            left[i] += sampleOut;
            if (right != nullptr)
                right[i] += sampleOut;
        }
    }

    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor(*this); }
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

private:
    double currentSampleRate = 44100.0;
    int rootMidiNote = 48;     // C3 default root
    double rootFreqHz = 130.81278265; // C3 in Hz
    double harmonicTilt = 0.65;
    double targetFreq = 130.81278265;
    double currentFreq = 130.81278265;
    double phase = 0.0;
    double tiltGain = 1.0;
    float velocityGain = 0.0f;
    int activeNote = -1;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new HarmonicSeriesSynthAudioProcessor();
}
