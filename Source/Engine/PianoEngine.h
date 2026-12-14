#pragma once

#include "SampleLoader.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace pianospace
{

struct EngineParams
{
    float volumeDb   = 0.0f;   // output level
    float tone       = 0.0f;   // -1 (darker) .. +1 (brighter)
    float dynamics   = 0.3f;   // 0 = every note the same level, 1 = full velocity range
    float releaseSec = 0.35f;  // damper release time
    float keyNoise   = 0.5f;   // key-release noise level (0.5 = as recorded)
    float room       = 0.15f;  // reverb amount
};

// The sound engine: a sampler voiced for the Salamander piano, plus key
// noise, a tone shelf and a room reverb. Independent of the plug-in wrapper
// so it can be driven offline by the render tool.
class PianoEngine
{
public:
    PianoEngine();
    ~PianoEngine();

    void prepare (double sampleRate, int maxBlockSize);

    // Called on the audio thread before each process().
    void setParams (const EngineParams& p) noexcept { params = p; }

    // Swap in a freshly loaded sample set. Safe to call from any thread;
    // briefly locks the audio thread and silences playing notes.
    void installSamples (std::unique_ptr<SampleSet> newSet);

    bool hasSamples() const noexcept { return samplesReady.load(); }

    void process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi);

    void allNotesOff();

    static constexpr int numVoices = 96;

private:
    class Voice;

    struct NoisePlayer
    {
        SampleData::Ptr sample;
        double position = 0.0;
        double increment = 1.0;
        float gain = 0.0f;
        int startOffset = 0;
    };

    struct Shelf
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float z1[2] {}, z2[2] {};

        void setHighShelf (double sampleRate, double freq, float gainDb);
        void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }

        inline float process (float x, int ch) noexcept
        {
            const float y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return y;
        }
    };

    void triggerKeyNoise (int key, int sampleOffset);
    void renderKeyNoise (juce::AudioBuffer<float>& buffer);

    juce::Synthesiser synth;
    EngineParams params;

    std::unique_ptr<SampleSet> sampleSet;
    juce::CriticalSection setLock;
    std::atomic<bool> samplesReady { false };

    std::array<NoisePlayer, 24> noisePlayers;
    std::array<int, 128> lastVelocity {};

    double sampleRate = 44100.0;
    Shelf shelf;
    float currentToneDb = 1000.0f;
    juce::Reverb reverb;
    juce::SmoothedValue<float> outputGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoEngine)
};

} // namespace pianospace
