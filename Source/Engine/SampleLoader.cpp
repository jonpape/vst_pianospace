#include "SampleLoader.h"
#include "SalamanderMap.h"

#include <algorithm>
#include <cmath>
#include <mutex>
#include <thread>

namespace pianospace
{

juce::StringArray qualityNames()
{
    return { "Light: 4 layers", "Standard: 8 layers", "Full: 16 layers" };
}

SampleData* PianoSound::sampleForVelocity (int velocity) const noexcept
{
    if (layers.empty())
        return nullptr;

    for (const auto& layer : layers)
        if (velocity <= layer.hiVelocity)
            return layer.sample.get();

    return layers.back().sample.get();
}

namespace
{
    std::vector<int> layersFor (Quality q)
    {
        switch (q)
        {
            case Quality::light:    return { 4, 8, 12, 16 };
            case Quality::standard: return { 2, 4, 6, 8, 10, 12, 14, 16 };
            case Quality::full:     break;
        }

        std::vector<int> all;
        for (int i = 1; i <= salamander::numLayers; ++i)
            all.push_back (i);
        return all;
    }

    // Longest stretch of each note kept in memory. Piano notes decay to
    // near-silence well before this; the tail is trimmed anyway (see below).
    double maxSecondsFor (Quality q)
    {
        switch (q)
        {
            case Quality::light:    return 14.0;
            case Quality::standard: return 20.0;
            case Quality::full:     return 24.0;
        }
        return 20.0;
    }

    // Decode a file into 16-bit stereo, trimming the near-silent tail.
    SampleData::Ptr decodeFile (juce::AudioFormatManager& formats,
                                const juce::File& file,
                                double maxSeconds)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

        if (reader == nullptr || reader->lengthInSamples <= 0)
            return nullptr;

        const auto sr = reader->sampleRate;
        const auto cap = (juce::int64) (maxSeconds * sr);
        const auto total = (int) std::min (reader->lengthInSamples, cap);
        const bool capped = reader->lengthInSamples > cap;

        SampleData::Ptr data = new SampleData();
        data->sampleRate = sr;
        data->pcm.resize ((size_t) total * 2);

        constexpr int chunkSize = 32768;
        juce::AudioBuffer<float> chunk (2, chunkSize);

        int lastLoudFrame = 0;
        constexpr int quietThreshold = 12; // about -69 dBFS

        for (int pos = 0; pos < total; pos += chunkSize)
        {
            const int num = std::min (chunkSize, total - pos);
            chunk.clear();
            reader->read (&chunk, 0, num, pos, true, true);

            const float* l = chunk.getReadPointer (0);
            const float* r = reader->numChannels > 1 ? chunk.getReadPointer (1) : l;
            int16_t* out = data->pcm.data() + (size_t) pos * 2;

            for (int i = 0; i < num; ++i)
            {
                const auto sl = (int16_t) juce::jlimit (-32768, 32767, (int) std::lround (l[i] * 32767.0f));
                const auto sr16 = (int16_t) juce::jlimit (-32768, 32767, (int) std::lround (r[i] * 32767.0f));
                out[i * 2] = sl;
                out[i * 2 + 1] = sr16;

                if (std::abs ((int) sl) > quietThreshold || std::abs ((int) sr16) > quietThreshold)
                    lastLoudFrame = pos + i;
            }
        }

        // Cut the tail once it has decayed into the noise floor, then fade
        // the last few milliseconds so the cut is inaudible.
        const int pad = (int) (0.05 * sr);
        const int newLength = std::min (total, lastLoudFrame + pad);
        const bool reachedCap = capped && newLength == total;
        const int fadeLength = std::min (newLength, (int) ((reachedCap ? 0.4 : 0.05) * sr));

        for (int i = 0; i < fadeLength; ++i)
        {
            const int frame = newLength - fadeLength + i;
            const float g = 1.0f - (float) (i + 1) / (float) fadeLength;
            data->pcm[(size_t) frame * 2]     = (int16_t) std::lround (data->pcm[(size_t) frame * 2] * g);
            data->pcm[(size_t) frame * 2 + 1] = (int16_t) std::lround (data->pcm[(size_t) frame * 2 + 1] * g);
        }

        data->numFrames = newLength;
        data->pcm.resize ((size_t) newLength * 2);
        data->pcm.shrink_to_fit();
        return data;
    }

    struct Job
    {
        juce::File file;
        double maxSeconds;
        SampleData::Ptr result;
    };
}

juce::File SampleLoader::resolveSampleDir (const juce::File& folder)
{
    if (! folder.isDirectory())
        return {};

    if (folder.getChildFile (salamander::probeFile).existsAsFile())
        return folder;

    auto nested = folder.getChildFile ("Samples");
    if (nested.getChildFile (salamander::probeFile).existsAsFile())
        return nested;

    return {};
}

juce::File SampleLoader::defaultFolder()
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
               .getChildFile ("Pianospace")
               .getChildFile ("SalamanderGrandPiano");
}

std::unique_ptr<SampleSet> SampleLoader::load (const juce::File& folder,
                                               Quality quality,
                                               std::function<bool()> shouldAbort,
                                               std::function<void (float)> onProgress)
{
    const auto dir = resolveSampleDir (folder);
    if (dir == juce::File())
        return nullptr;

    const auto layers = layersFor (quality);
    const auto maxSeconds = maxSecondsFor (quality);

    // Build the job list: notes first, then release noises.
    std::vector<Job> jobs;
    jobs.reserve (salamander::regions.size() * layers.size() + 88);

    for (const auto& region : salamander::regions)
        for (int layer : layers)
            jobs.push_back ({ dir.getChildFile (juce::String (region.name) + "v" + juce::String (layer) + ".flac"),
                              maxSeconds, nullptr });

    const auto firstNoiseJob = jobs.size();
    for (int key = salamander::lowestKey; key <= salamander::highestKey; ++key)
        jobs.push_back ({ dir.getChildFile ("rel" + juce::String (key - salamander::lowestKey + 1) + ".flac"),
                          4.0, nullptr });

    // Decode in parallel.
    std::atomic<size_t> next { 0 };
    std::atomic<size_t> done { 0 };
    std::atomic<bool> aborted { false };

    const auto hw = std::max (1u, std::thread::hardware_concurrency());
    const auto numWorkers = (int) std::clamp (hw > 1 ? hw - 1 : 1u, 1u, 6u);

    auto worker = [&]
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();

        for (;;)
        {
            if (aborted.load())
                return;

            const auto index = next.fetch_add (1);
            if (index >= jobs.size())
                return;

            auto& job = jobs[index];
            if (job.file.existsAsFile())
                job.result = decodeFile (formats, job.file, job.maxSeconds);

            ++done;
        }
    };

    std::vector<std::thread> threads;
    for (int i = 0; i < numWorkers; ++i)
        threads.emplace_back (worker);

    while (done.load() < jobs.size())
    {
        if (shouldAbort && shouldAbort())
        {
            aborted = true;
            break;
        }

        if (onProgress)
            onProgress ((float) done.load() / (float) jobs.size());

        std::this_thread::sleep_for (std::chrono::milliseconds (50));
    }

    for (auto& t : threads)
        t.join();

    if (aborted)
        return nullptr;

    if (onProgress)
        onProgress (1.0f);

    // Assemble the sample set.
    auto set = std::make_unique<SampleSet>();
    size_t jobIndex = 0;

    for (const auto& region : salamander::regions)
    {
        PianoSound::Ptr sound = new PianoSound();
        sound->loKey = region.loKey;
        sound->hiKey = region.hiKey;
        sound->rootKey = region.rootKey;
        sound->undampedReleaseSec = region.undampedReleaseSec;

        for (int layer : layers)
        {
            auto& job = jobs[jobIndex++];

            if (job.result == nullptr)
            {
                ++set->filesMissing;
                continue;
            }

            ++set->filesLoaded;
            set->bytes += job.result->bytes();
            sound->layers.push_back ({ salamander::layerHiVelocity[(size_t) layer - 1], job.result });
        }

        if (! sound->layers.empty())
            set->sounds.add (sound);
    }

    for (int key = salamander::lowestKey; key <= salamander::highestKey; ++key)
    {
        auto& job = jobs[firstNoiseJob + (size_t) (key - salamander::lowestKey)];
        if (job.result != nullptr)
        {
            set->bytes += job.result->bytes();
            set->releaseNoise[(size_t) key] = job.result;
        }
    }

    if (set->sounds.isEmpty())
        return nullptr;

    return set;
}

} // namespace pianospace
