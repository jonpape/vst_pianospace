#include "SampleLoader.h"
#include "SalamanderMap.h"
#include "RhodesMap.h"
#include "SfzReader.h"

#include <algorithm>
#include <cmath>
#include <thread>

namespace pianospace
{

juce::StringArray instrumentNames()
{
    return { "Grand Piano", "Rhodes" };
}

juce::StringArray qualityNames()
{
    return { "Light: 4 layers", "Standard: 8 layers", "Full: 16 layers" };
}

const Region* InstrumentSound::findRegion (int note, int velocity) const noexcept
{
    const Region* fallback = nullptr;
    int fallbackDistance = 1000;

    for (const auto& r : regions)
    {
        if (note < r.loKey || note > r.hiKey)
            continue;

        if (velocity >= r.loVel && velocity <= r.hiVel)
            return &r;

        // No exact velocity match (e.g. a layer failed to load): use the
        // nearest layer for this key instead of going silent.
        const int distance = velocity < r.loVel ? r.loVel - velocity : velocity - r.hiVel;
        if (distance < fallbackDistance)
        {
            fallbackDistance = distance;
            fallback = &r;
        }
    }

    return fallback;
}

namespace
{
    // A sample file to decode.
    struct Job
    {
        juce::File file;
        double maxSeconds;
        SampleData::Ptr result;
    };

    // What a load is going to build, before any audio is decoded.
    struct Plan
    {
        std::vector<Job> jobs;
        std::vector<std::pair<Region, size_t>> regions;      // region + job index
        std::vector<std::pair<int, size_t>> releaseNoise;    // key + job index

        // Files shared by several regions are decoded once.
        size_t addJob (const juce::File& file, double maxSeconds)
        {
            for (size_t i = 0; i < jobs.size(); ++i)
                if (jobs[i].file == file)
                    return i;

            jobs.push_back ({ file, maxSeconds, nullptr });
            return jobs.size() - 1;
        }
    };

    //==========================================================================
    std::vector<int> grandLayersFor (Quality q)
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
    // near-silence well before this; the tail is trimmed anyway.
    double grandMaxSecondsFor (Quality q)
    {
        switch (q)
        {
            case Quality::light:    return 14.0;
            case Quality::standard: return 20.0;
            case Quality::full:     return 24.0;
        }
        return 20.0;
    }

    Plan planGrand (const juce::File& dir, Quality quality)
    {
        Plan plan;
        const auto layers = grandLayersFor (quality);
        const auto maxSeconds = grandMaxSecondsFor (quality);

        for (const auto& reg : salamander::regions)
        {
            int loVel = 1;

            for (int layer : layers)
            {
                const auto file = dir.getChildFile (juce::String (reg.name) + "v" + juce::String (layer) + ".flac");
                const auto hiVel = salamander::layerHiVelocity[(size_t) layer - 1];

                Region r;
                r.loKey = reg.loKey;
                r.hiKey = reg.hiKey;
                r.rootKey = reg.rootKey;
                r.loVel = loVel;
                r.hiVel = hiVel;
                r.undamped = reg.undampedReleaseSec > 0.0f;
                r.releaseSec = r.undamped ? reg.undampedReleaseSec : 0.35f;

                plan.regions.push_back ({ r, plan.addJob (file, maxSeconds) });
                loVel = hiVel + 1;
            }
        }

        for (int key = salamander::lowestKey; key <= salamander::highestKey; ++key)
        {
            const auto file = dir.getChildFile ("rel" + juce::String (key - salamander::lowestKey + 1) + ".flac");
            plan.releaseNoise.push_back ({ key, plan.addJob (file, 4.0) });
        }

        return plan;
    }

    Plan planRhodes (const juce::File& dir)
    {
        Plan plan;
        const auto mapping = dir.getChildFile (rhodes::mappingFile);
        const auto parsed = SfzReader::parseFile (mapping);

        if (parsed.empty())
            return plan;

        // Widen the outermost regions so all 88 keys play.
        int lowest = 127, highest = 0;
        for (const auto& p : parsed)
        {
            lowest = std::min (lowest, p.loKey);
            highest = std::max (highest, p.hiKey);
        }

        for (const auto& p : parsed)
        {
            Region r;
            r.loKey = p.loKey == lowest ? std::min (p.loKey, rhodes::lowestKey) : p.loKey;
            r.hiKey = p.hiKey == highest ? std::max (p.hiKey, rhodes::highestKey) : p.hiKey;
            r.loVel = std::max (1, p.loVel);
            r.hiVel = p.hiVel;
            r.rootKey = p.rootKey;
            r.releaseSec = p.releaseSec > 0.0f ? p.releaseSec : 0.3f;
            r.gain = juce::Decibels::decibelsToGain (p.volumeDb);

            // Rhodes notes can sustain a long time; 25 s covers the samples.
            plan.regions.push_back ({ r, plan.addJob (mapping.getSiblingFile (p.sample), 25.0) });
        }

        return plan;
    }

    //==========================================================================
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

    // Decode all jobs on a few worker threads. Returns false if aborted.
    bool decodeAll (std::vector<Job>& jobs,
                    const std::function<bool()>& shouldAbort,
                    const std::function<void (float)>& onProgress)
    {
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

        return ! aborted;
    }
}

//==============================================================================
juce::File SampleLoader::resolveSampleDir (const juce::File& folder, Instrument instrument)
{
    if (! folder.isDirectory())
        return {};

    if (instrument == Instrument::rhodes)
    {
        // Accept the downloaded repo folder, or the jRhodes3d-st folder inside it.
        if (folder.getChildFile (rhodes::mappingFile).existsAsFile())
            return folder;

        auto nested = folder.getChildFile (rhodes::sampleSubfolder);
        if (nested.getChildFile (rhodes::mappingFile).existsAsFile())
            return nested;

        return {};
    }

    if (folder.getChildFile (salamander::probeFile).existsAsFile())
        return folder;

    auto nested = folder.getChildFile ("Samples");
    if (nested.getChildFile (salamander::probeFile).existsAsFile())
        return nested;

    return {};
}

juce::File SampleLoader::defaultFolder (Instrument instrument)
{
    return juce::File::getSpecialLocation (juce::File::userMusicDirectory)
               .getChildFile ("Pianospace")
               .getChildFile (instrument == Instrument::rhodes ? "jRhodes3d" : "SalamanderGrandPiano");
}

std::unique_ptr<SampleSet> SampleLoader::load (const juce::File& folder,
                                               Instrument instrument,
                                               Quality quality,
                                               std::function<bool()> shouldAbort,
                                               std::function<void (float)> onProgress)
{
    const auto dir = resolveSampleDir (folder, instrument);
    if (dir == juce::File())
        return nullptr;

    auto plan = instrument == Instrument::rhodes ? planRhodes (dir) : planGrand (dir, quality);
    if (plan.jobs.empty())
        return nullptr;

    if (! decodeAll (plan.jobs, shouldAbort, onProgress))
        return nullptr;

    if (onProgress)
        onProgress (1.0f);

    // Assemble the sample set.
    auto set = std::make_unique<SampleSet>();
    set->instrument = instrument;
    set->sound = new InstrumentSound();

    const auto firstNoiseJob = plan.releaseNoise.empty() ? plan.jobs.size() : plan.releaseNoise.front().second;

    for (size_t i = 0; i < plan.jobs.size(); ++i)
    {
        const auto& job = plan.jobs[i];
        if (job.result != nullptr)
            set->bytes += job.result->bytes();

        if (i < firstNoiseJob) // count note samples only
        {
            if (job.result != nullptr) ++set->filesLoaded;
            else                       ++set->filesMissing;
        }
    }

    for (auto& [region, jobIndex] : plan.regions)
    {
        auto& job = plan.jobs[jobIndex];
        if (job.result == nullptr)
            continue;

        region.sample = job.result;
        set->sound->regions.push_back (region);
        set->sound->lowestKey = std::min (set->sound->lowestKey, region.loKey);
        set->sound->highestKey = std::max (set->sound->highestKey, region.hiKey);
    }

    for (auto& [key, jobIndex] : plan.releaseNoise)
        if (plan.jobs[jobIndex].result != nullptr)
            set->releaseNoise[(size_t) key] = plan.jobs[jobIndex].result;

    if (set->sound->regions.empty())
        return nullptr;

    return set;
}

} // namespace pianospace
