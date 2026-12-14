#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace pianospace
{

enum class Instrument
{
    grand = 0,   // Salamander Grand Piano V3 (Yamaha C5)
    rhodes = 1   // jRhodes3d (1977 Rhodes Mark I Stage 73)
};

juce::StringArray instrumentNames();

// How many of the grand's 16 recorded velocity layers to load. Fewer layers
// use less memory and load faster; more layers give smoother dynamics.
// (The Rhodes is small, so it always loads all of its layers.)
enum class Quality
{
    light = 0,      // 4 layers
    standard = 1,   // 8 layers
    full = 2        // all 16 layers
};

juce::StringArray qualityNames();

// One decoded sample, kept in memory as interleaved stereo 16-bit PCM to
// halve memory use compared with float.
class SampleData : public juce::ReferenceCountedObject
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<SampleData>;

    std::vector<int16_t> pcm;   // L R L R ...
    int numFrames = 0;
    double sampleRate = 48000.0;

    size_t bytes() const noexcept { return pcm.size() * sizeof (int16_t); }
};

// One sample mapped to a range of keys and velocities.
struct Region
{
    int loKey = 0, hiKey = 127;
    int loVel = 1, hiVel = 127;
    int rootKey = 60;

    // Release time at the Release knob's default setting. The knob scales it.
    float releaseSec = 0.35f;

    // Keys with no damper (top of the grand): they ring for at least
    // releaseSec whatever the Release knob says.
    bool undamped = false;

    float gain = 1.0f;   // per-region level from the mapping

    SampleData::Ptr sample;
};

// The whole instrument as a single synth sound; voices pick a region by
// key and velocity when a note starts.
class InstrumentSound : public juce::SynthesiserSound
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<InstrumentSound>;

    std::vector<Region> regions;
    int lowestKey = 127, highestKey = 0;

    bool appliesToNote (int note) override     { return note >= lowestKey && note <= highestKey; }
    bool appliesToChannel (int) override       { return true; }

    const Region* findRegion (int note, int velocity) const noexcept;
};

// Everything produced by one load.
struct SampleSet
{
    Instrument instrument = Instrument::grand;
    InstrumentSound::Ptr sound;
    std::array<SampleData::Ptr, 128> releaseNoise;   // grand only

    size_t bytes = 0;
    int filesLoaded = 0;
    int filesMissing = 0;
};

class SampleLoader
{
public:
    // Returns the folder that directly holds the instrument's sample files,
    // given that folder or the top of the downloaded sample set.
    // Returns an empty File if the folder doesn't contain the instrument.
    static juce::File resolveSampleDir (const juce::File& folder, Instrument instrument);

    // Default install locations used by scripts/get-samples.sh:
    // ~/Music/Pianospace/SalamanderGrandPiano and ~/Music/Pianospace/jRhodes3d
    static juce::File defaultFolder (Instrument instrument);

    // Decodes the sample set. Runs on the calling thread (with a few worker
    // threads for decoding). Returns nullptr if aborted or nothing loaded.
    static std::unique_ptr<SampleSet> load (const juce::File& folder,
                                            Instrument instrument,
                                            Quality quality,
                                            std::function<bool()> shouldAbort,
                                            std::function<void (float)> onProgress);
};

} // namespace pianospace
