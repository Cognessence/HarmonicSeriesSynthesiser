#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <memory>
#include <vector>

class HarmonicSeriesSynthesiserAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit HarmonicSeriesSynthesiserAudioProcessorEditor(HarmonicSeriesSynthesiserAudioProcessor&);
    ~HarmonicSeriesSynthesiserAudioProcessorEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    struct RotaryKnob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<SliderAttachment> attachment;
    };

    void addKnob(const juce::String& paramID, const juce::String& text);
    void addChoice(const juce::String& paramID, const juce::String& text, juce::ComboBox& box);

    HarmonicSeriesSynthesiserAudioProcessor& audioProcessor;

    juce::Label titleLabel;
    std::vector<std::unique_ptr<RotaryKnob>> knobs;

    juce::ComboBox osc1WaveBox;
    juce::ComboBox osc2WaveBox;
    juce::ComboBox filterTypeBox;
    juce::ComboBox filterSlopeBox;
    juce::ComboBox lfoSyncDivBox;
    juce::ComboBox lfoDestBox;
    juce::ToggleButton lfoSyncButton { "Sync" };

    std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
    std::unique_ptr<ButtonAttachment> lfoSyncAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HarmonicSeriesSynthesiserAudioProcessorEditor)
};
