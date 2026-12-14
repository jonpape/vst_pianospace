#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace pianospace;

namespace
{
    namespace ids
    {
        const juce::Identifier samplesPath { "samplesPath" };       // grand
        const juce::Identifier rhodesPath { "rhodesPath" };
        const juce::Identifier quality { "quality" };
        const juce::Identifier instrument { "instrument" };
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

    void start (const juce::File& f, Instrument i, Quality q)
    {
        stopThread (10000);
        folder = f;
        instrument = i;
        quality = q;
        startThread (juce::Thread::Priority::low);
    }

    void run() override
    {
        if (SampleLoader::resolveSampleDir (folder, instrument) == juce::File())
        {
            owner.setStatus (LoadState::missing,
                             instrument == Instrument::rhodes
                                 ? "Rhodes samples not found. Choose the jRhodes3d folder, or run get-samples.sh."
                                 : "Piano samples not found. Choose the Salamander folder, or run get-samples.sh.");
            return;
        }

        owner.loadProgress = 0.0f;
        owner.setStatus (LoadState::loading, "Loading samples...");

        auto set = SampleLoader::load (folder, instrument, quality,
                                       [this] { return threadShouldExit(); },
                                       [this] (float p) { owner.loadProgress = p; });

        if (threadShouldExit())
            return;

        if (set == nullptr)
        {
            owner.setStatus (LoadState::missing, "No playable samples in that folder.");
            return;
        }

        const auto summary = (instrument == Instrument::rhodes ? juce::String ("Rhodes: 5 layers")
                                                               : qualityNames()[(int) quality])
                           + "  |  " + formatMB (set->bytes) + " in memory"
                           + (set->filesMissing > 0 ? "  |  " + juce::String (set->filesMissing) + " files missing" : juce::String());

        owner.engine.installSamples (std::move (set));
        owner.setStatus (LoadState::ready, summary);
    }

private:
    PianospaceProcessor& owner;
    juce::File folder;
    Instrument instrument = Instrument::grand;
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
    drive    = apvts.getRawParameterValue ("drive");
    tremRate = apvts.getRawParameterValue ("tremrate");
    tremDepth = apvts.getRawParameterValue ("tremdepth");

    apvts.state.setProperty (ids::samplesPath, SampleLoader::defaultFolder (Instrument::grand).getFullPathName(), nullptr);
    apvts.state.setProperty (ids::rhodesPath, SampleLoader::defaultFolder (Instrument::rhodes).getFullPathName(), nullptr);
    apvts.state.setProperty (ids::quality, (int) Quality::standard, nullptr);
    apvts.state.setProperty (ids::instrument, (int) Instrument::grand, nullptr);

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

    // Rhodes only
    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "drive", 1 }, "Drive",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.2f, percent));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "tremrate", 1 }, "Tremolo Rate",
        NormalisableRange<float> (0.5f, 10.0f, 0.01f, 0.5f), 4.5f,
        AudioParameterFloatAttributes().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " Hz"; })));

    layout.add (std::make_unique<AudioParameterFloat> (
        ParameterID { "tremdepth", 1 }, "Tremolo Depth",
        NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.4f, percent));

    return layout;
}

//==============================================================================
void PianospaceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, samplesPerBlock);
    setLatencySamples (engine.getLatencySamples());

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
    p.release    = release->load();
    p.keyNoise   = keyNoise->load();
    p.room       = room->load();
    p.drive      = drive->load();
    p.tremRate   = tremRate->load();
    p.tremDepth  = tremDepth->load();
    engine.setParams (p);

    engine.process (buffer, midi);
}

//==============================================================================
juce::Identifier PianospaceProcessor::folderPropertyFor (Instrument i)
{
    return i == Instrument::rhodes ? ids::rhodesPath : ids::samplesPath;
}

Instrument PianospaceProcessor::getInstrument() const
{
    return (Instrument) juce::jlimit (0, 1, (int) apvts.state.getProperty (ids::instrument, (int) Instrument::grand));
}

void PianospaceProcessor::setInstrument (Instrument i)
{
    if (i == getInstrument())
        return;

    apvts.state.setProperty (ids::instrument, (int) i, nullptr);
    requestLoad();
}

juce::File PianospaceProcessor::getSampleFolder() const
{
    return juce::File (apvts.state.getProperty (folderPropertyFor (getInstrument())).toString());
}

void PianospaceProcessor::setSampleFolder (const juce::File& folder)
{
    apvts.state.setProperty (folderPropertyFor (getInstrument()), folder.getFullPathName(), nullptr);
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

    // Quality only applies to the grand.
    if (getInstrument() == Instrument::grand)
        requestLoad();
}

void PianospaceProcessor::requestLoad()
{
    loadRequested = true;
    loader->start (getSampleFolder(), getInstrument(), getQuality());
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
    const auto oldInstrument = getInstrument();
    const auto oldFolder = getSampleFolder();
    const auto oldQuality = getQuality();

    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));

    // Fill in anything missing (older saves), and fall back to the default
    // folders if the saved ones have gone away (e.g. a project opened on
    // another machine).
    for (auto instrument : { Instrument::grand, Instrument::rhodes })
    {
        const auto prop = folderPropertyFor (instrument);
        const auto saved = juce::File (apvts.state.getProperty (prop).toString());
        const auto fallback = SampleLoader::defaultFolder (instrument);

        if (! apvts.state.hasProperty (prop)
            || (SampleLoader::resolveSampleDir (saved, instrument) == juce::File()
                && SampleLoader::resolveSampleDir (fallback, instrument) != juce::File()))
            apvts.state.setProperty (prop, fallback.getFullPathName(), nullptr);
    }

    if (! apvts.state.hasProperty (ids::quality))
        apvts.state.setProperty (ids::quality, (int) Quality::standard, nullptr);

    if (! apvts.state.hasProperty (ids::instrument))
        apvts.state.setProperty (ids::instrument, (int) Instrument::grand, nullptr);

    const bool changed = getInstrument() != oldInstrument
                      || getSampleFolder() != oldFolder
                      || getQuality() != oldQuality;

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
