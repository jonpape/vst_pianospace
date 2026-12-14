#pragma once

#include "PluginProcessor.h"
#include "PianospaceLookAndFeel.h"

class PianospaceEditor : public juce::AudioProcessorEditor,
                         private juce::Timer
{
public:
    explicit PianospaceEditor (PianospaceProcessor&);
    ~PianospaceEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void timerCallback() override;
    void chooseFolder();
    void addKnob (Knob& knob, const juce::String& paramId, const juce::String& name);

    PianospaceProcessor& processor;
    PianospaceLookAndFeel lnf;

    Knob volume, tone, dynamics, release, keyNoise, room;

    juce::TextButton folderButton { "Samples folder..." };
    juce::TextButton helpButton { "Get samples" };
    juce::ComboBox qualityBox;
    juce::Label statusLabel;

    std::unique_ptr<juce::FileChooser> chooser;
    PianospaceProcessor::LoadState lastState = PianospaceProcessor::LoadState::idle;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianospaceEditor)
};
