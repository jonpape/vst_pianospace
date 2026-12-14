#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace pianospace;

namespace
{
    namespace ids
    {
        const juce::Identifier samplesPath { "samplesPath" };
        const juce::Identifier quality { "quality" };
    }

    juce::String formatMB (size_t bytes)
    {
        return juce::String (juce::roundToInt ((double) bytes / (1024.0 * 1024.0))) + " MB";
    }
}

//==============================================================================
class PianospaceProcessor::LoaderThread : public juce::Thread
{
public:
    explicit LoaderThread (PianospaceProcessor& p) : juce::Thread ("Pianospace sample loader"), owner (p) {}

    ~LoaderThread() override { stopThread (10000); }

    void start (const juce::File& f, Quality q)
    {
        stopThread (10000);
        folder = f;
        quality = q;
        startThread (juce::Thread::Priority::low);
    }

    void run() override
    {
        if (SampleLoader::resolveSampleDir (folder) == juce::File())
        {
            owner.setStatus (LoadState::missing, "Samples not found. Choose the Salamander folder, or run scripts/get-samples.sh.");
            return;
        }

        owner.loadProgress = 0.0f;
        owner.setStatus (LoadState::loading, "Loading samples...");

        auto set = SampleLoader::load (folder, quality,
                                       [this] { return threadShouldExit(); },
                                       [this] (float p) { owner.loadProgress = p; });

        if (threadShouldExit())
            return;

        if (set == nullptr)
        {
            owner.setStatus (LoadState::missing, "No playable samples in that folder.");
            return;
        }

        const auto summary = qualityNames()[(int) quality] + "  |  "
                           + formatMB (set->bytes) + " in memory"
                           + (set->filesMissing > 0 ? "  |  " + juce::String (set->filesMissing) + " files missing" : juce::String());

        owner.engine.installSamples (std::move (set));
        owner.setStatus (LoadState::ready, summary);
    }

private:
    PianospaceProcessor& owner;
    juce::File folder;
    Quality quality = Quality::standard;
};

//==============================================================================
PianospaceProcessor::PianospaceProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Pianospace", createLayout())
{
    volume   = apvts.getRawParameterValue ("volume");
    tone     = apvts.getRawParameterValue ("tone");
    dynamics = apvts.getRawParameterValue ("dynamics");
    release  = apvts.getRawParameterValue ("release");
    keyNoise = apvts.getRawParameterValue ("keynoise");
    room     = apvts.getRawParameterValue ("room");

    apvts.state.setProperty (ids::samplesPath, SampleLoader::defaultFolder().getFullPathName(), nullptr);
    apvts.state.setProperty (ids::quality, (int) Quality::standard, nullptr);

    loader = std::make_unique<LoaderThread> (*this);
    setStatus (LoadState::idle, "Waiting for host...");
}

PianospaceProcessor::~PianospaceProcessor()
{
    loader = nullptr; // stops and joins the loader before the engine goes away
}

juce::AudioProcessorValueTreeState::ParameterLayout PianospaceProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto percent = AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + "%"; });

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "volume", 1 }, "Volume",
        NormalisableRange<float> (-36.0f, 6.0f, 0.1f, 2.0f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "tone", 1 }, "Tone",
        NormalisableRange<float> (-1.0f, 1.0f, 0.01f), 0.0f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int)
            {
                if (std::abs (v) < 0.005f) return String ("Neutral");
                return (v < 0 ? String ("Darker ") : String ("Brighter ")) + String (roundToInt (std::abs (v) * 100.0f)) + "%";
            })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "dynamics", 1 }, "Dynamics",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.3f, percent));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "release", 1 }, "Release",
        NormalisableRange<float> (0.05f, 3.0f, 0.01f, 0.5f), 0.35f,
        AudioParameterFloatAttributes().withLabel ("s")
            .withStringFromValueFunction ([] (float v, int) { return String (v, 2) + " s"; })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "keynoise", 1 }, "Key Noise",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f, percent));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "room", 1 }, "Room",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.15f, percent));

    return layout;
}

//==============================================================================
void PianospaceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);

    // Samples are loaded lazily, the first time the host gets us ready to
    // play, so plug-in scanning stays quick.
    if (! loadRequested)
        requestLoad();
}

bool PianospaceProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void PianospaceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    EngineParams p;
    p.volumeDb   = volume->load();
    p.tone       = tone->load();
    p.dynamics   = dynamics->load();
    p.releaseSec = release->load();
    p.keyNoise   = keyNoise->load();
    p.room       = room->load();
    engine.setParams (p);

    engine.process (buffer, midi);
}

//==============================================================================
juce::File PianospaceProcessor::getSampleFolder() const
{
    return juce::File (apvts.state.getProperty (ids::samplesPath).toString());
}

void PianospaceProcessor::setSampleFolder (const juce::File& folder)
{
    apvts.state.setProperty (ids::samplesPath, folder.getFullPathName(), nullptr);
    requestLoad();
}

Quality PianospaceProcessor::getQuality() const
{
    return (Quality) juce::jlimit (0, 2, (int) apvts.state.getProperty (ids::quality, (int) Quality::standard));
}

void PianospaceProcessor::setQuality (Quality q)
{
    if (q == getQuality() && loadState.load() == LoadState::ready)
        return;

    apvts.state.setProperty (ids::quality, (int) q, nullptr);
    requestLoad();
}

void PianospaceProcessor::requestLoad()
{
    loadRequested = true;
    loader->start (getSampleFolder(), getQuality());
}

void PianospaceProcessor::setStatus (LoadState s, const juce::String& text)
{
    const juce::ScopedLock sl (statusLock);
    statusText = text;
    loadState = s;
}

juce::String PianospaceProcessor::getStatusText() const
{
    const juce::ScopedLock sl (statusLock);
    return statusText;
}

//==============================================================================
void PianospaceProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void PianospaceProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const auto oldFolder = getSampleFolder();
    const auto oldQuality = getQuality();

    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));

    // Fall back to the default folder if the saved one has gone away
    // (e.g. a project opened on another machine).
    if (SampleLoader::resolveSampleDir (getSampleFolder()) == juce::File()
        && SampleLoader::resolveSampleDir (SampleLoader::defaultFolder()) != juce::File())
        apvts.state.setProperty (ids::samplesPath, SampleLoader::defaultFolder().getFullPathName(), nullptr);

    if (! apvts.state.hasProperty (ids::quality))
        apvts.state.setProperty (ids::quality, (int) Quality::standard, nullptr);

    const bool changed = getSampleFolder() != oldFolder || getQuality() != oldQuality;

    if (loadRequested && changed)
        requestLoad();
}

//==============================================================================
juce::AudioProcessorEditor* PianospaceProcessor::createEditor()
{
    return new PianospaceEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PianospaceProcessor();
}
