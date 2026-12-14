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

// How many of the 16 recorded velocity layers to load. Fewer layers use
// less memory and load faster; more layers give smoother dynamics.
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

// One key range of the piano (a single recorded note) with its velocity layers.
class PianoSound : public juce::SynthesiserSound
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<PianoSound>;

    struct Layer
    {
        int hiVelocity;
        SampleData::Ptr sample;
    };

    int loKey = 0, hiKey = 0, rootKey = 60;
    float undampedReleaseSec = 0.0f;
    std::vector<Layer> layers; // sorted by hiVelocity, ascending

    bool appliesToNote (int note) override     { return note >= loKey && note <= hiKey; }
    bool appliesToChannel (int) override       { return true; }

    SampleData* sampleForVelocity (int velocity) const noexcept;
};

// Everything produced by one load: the playable key ranges plus the
// key-release noises.
struct SampleSet
{
    juce::ReferenceCountedArray<PianoSound> sounds;
    std::array<SampleData::Ptr, 128> releaseNoise;

    size_t bytes = 0;
    int filesLoaded = 0;
    int filesMissing = 0;
};

class SampleLoader
{
public:
    // Returns the folder that directly holds the .flac files, given either
    // that folder or its parent (the folder containing "Samples/").
    // Returns an empty File if the folder isn't a Salamander sample folder.
    static juce::File resolveSampleDir (const juce::File& folder);

    // Default install location used by scripts/get-samples.sh:
    // ~/Music/Pianospace/SalamanderGrandPiano
    static juce::File defaultFolder();

    // Decodes the sample set. Runs on the calling thread (with a few worker
    // threads for decoding). Returns nullptr if aborted or nothing loaded.
    static std::unique_ptr<SampleSet> load (const juce::File& folder,
                                            Quality quality,
                                            std::function<bool()> shouldAbort,
                                            std::function<void (float)> onProgress);
};

} // namespace pianospace
