#pragma once

#include "Engine/PianoEngine.h"

#include <juce_audio_processors/juce_audio_processors.h>

class PianospaceProcessor : public juce::AudioProcessor
{
public:
    enum class LoadState { idle, loading, ready, missing };

    PianospaceProcessor();
    ~PianospaceProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Grand"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState& getParameters() noexcept { return apvts; }

    pianospace::Instrument getInstrument() const;
    void setInstrument (pianospace::Instrument i);

    // Sample folder for the current instrument.
    juce::File getSampleFolder() const;
    void setSampleFolder (const juce::File& folder);

    pianospace::Quality getQuality() const;
    void setQuality (pianospace::Quality q);

    // Starts loading the samples if that hasn't happened yet.
    void ensureSamplesRequested() { if (! loadRequested) requestLoad(); }

    LoadState getLoadState() const noexcept   { return loadState.load(); }
    float getLoadProgress() const noexcept    { return loadProgress.load(); }
    juce::String getStatusText() const;

private:
    class LoaderThread;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void requestLoad();
    static juce::Identifier folderPropertyFor (pianospace::Instrument i);
    void setStatus (LoadState s, const juce::String& text);

    juce::AudioProcessorValueTreeState apvts;
    pianospace::PianoEngine engine;

    std::atomic<float>* volume = nullptr;
    std::atomic<float>* tone = nullptr;
    std::atomic<float>* dynamics = nullptr;
    std::atomic<float>* release = nullptr;
    std::atomic<float>* keyNoise = nullptr;
    std::atomic<float>* room = nullptr;
    std::atomic<float>* drive = nullptr;
    std::atomic<float>* tremRate = nullptr;
    std::atomic<float>* tremDepth = nullptr;

    std::unique_ptr<LoaderThread> loader;
    bool loadRequested = false;

    std::atomic<LoadState> loadState { LoadState::idle };
    std::atomic<float> loadProgress { 0.0f };
    mutable juce::CriticalSection statusLock;
    juce::String statusText;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianospaceProcessor)
};
