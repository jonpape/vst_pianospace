// Offline render test for the Pianospace engine.
//
//   pianospace-render <sample-folder> <out.wav> [grand|rhodes] [light|standard|full] [param=value ...]
//
// Params: drive, tremdepth, tremrate, room, tone, dynamics, release, volume
//
// Loads the samples, plays a short passage (scale across velocities, a
// pedalled chord, staccato top notes, a low octave) and writes a WAV file.

#include "Engine/PianoEngine.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

using namespace pianospace;

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cerr << "usage: pianospace-render <sample-folder> <out.wav> [grand|rhodes] [light|standard|full] [param=value ...]\n";
        return 1;
    }

    const juce::File folder (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    const juce::File outFile (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));

    auto instrument = Instrument::grand;
    auto quality = Quality::light;
    EngineParams params;

    for (int i = 3; i < argc; ++i)
    {
        const juce::String arg (argv[i]);

        if (arg == "grand")         instrument = Instrument::grand;
        else if (arg == "rhodes")   instrument = Instrument::rhodes;
        else if (arg == "light")    quality = Quality::light;
        else if (arg == "standard") quality = Quality::standard;
        else if (arg == "full")     quality = Quality::full;
        else if (arg.contains ("="))
        {
            const auto key = arg.upToFirstOccurrenceOf ("=", false, false);
            const auto value = arg.fromFirstOccurrenceOf ("=", false, false).getFloatValue();

            if (key == "drive")          params.drive = value;
            else if (key == "tremdepth") params.tremDepth = value;
            else if (key == "tremrate")  params.tremRate = value;
            else if (key == "room")      params.room = value;
            else if (key == "tone")      params.tone = value;
            else if (key == "dynamics")  params.dynamics = value;
            else if (key == "release")   params.release = value;
            else if (key == "volume")    params.volumeDb = value;
        }
    }

    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    auto set = SampleLoader::load (folder, instrument, quality, {}, {});
    const auto t1 = juce::Time::getMillisecondCounterHiRes();

    if (set == nullptr)
    {
        std::cerr << "No samples found in " << folder.getFullPathName() << "\n";
        return 1;
    }

    std::cout << "Loaded " << set->filesLoaded << " files (" << set->filesMissing << " missing), "
              << juce::String ((double) set->bytes / (1024.0 * 1024.0), 1) << " MB in memory, "
              << juce::String ((t1 - t0) / 1000.0, 2) << " s\n";

    constexpr double sr = 44100.0;
    constexpr int block = 512;
    const int totalSamples = (int) (sr * 16.0);

    PianoEngine engine;
    engine.prepare (sr, block);
    engine.installSamples (std::move (set));
    engine.setParams (params);

    // Build the test passage.
    juce::MidiBuffer all;
    auto at = [] (double seconds) { return (int) (seconds * sr); };
    auto note = [&] (double start, double length, int key, int vel)
    {
        all.addEvent (juce::MidiMessage::noteOn (1, key, (juce::uint8) vel), at (start));
        all.addEvent (juce::MidiMessage::noteOff (1, key), at (start + length));
    };

    // C major scale, velocity rising from pp to ff
    const int scale[] = { 60, 62, 64, 65, 67, 69, 71, 72 };
    for (int i = 0; i < 8; ++i)
        note (i * 0.3, 0.28, scale[i], 15 + i * 16);

    // Pedalled chord, released while the pedal is still down
    all.addEvent (juce::MidiMessage::controllerEvent (1, 64, 127), at (2.8));
    for (int k : { 48, 55, 60, 64, 67 })
        note (3.0, 0.4, k, 80);
    all.addEvent (juce::MidiMessage::controllerEvent (1, 64, 0), at (7.0));

    // Staccato top notes (undamped region) and a repeated note
    for (int i = 0; i < 4; ++i)
        note (7.5 + i * 0.2, 0.1, 96 + i * 2, 90);
    for (int i = 0; i < 4; ++i)
        note (8.6 + i * 0.15, 0.12, 69, 100);

    // Low octave, loud
    note (9.6, 2.5, 21, 120);
    note (9.6, 2.5, 33, 120);

    // Pitch check: A4 alone, medium velocity (sample A4 is the root)
    note (12.5, 2.0, 69, 64);
    // B4 is pitch-shifted from C5 (down a semitone)
    note (14.5, 1.0, 71, 64);

    juce::AudioBuffer<float> out (2, totalSamples);
    juce::AudioBuffer<float> blockBuffer (2, block);

    float peak = 0.0f;
    const auto r0 = juce::Time::getMillisecondCounterHiRes();

    for (int pos = 0; pos < totalSamples; pos += block)
    {
        const int n = std::min (block, totalSamples - pos);
        blockBuffer.setSize (2, n, false, false, true);

        juce::MidiBuffer midi;
        for (const auto meta : all)
            if (meta.samplePosition >= pos && meta.samplePosition < pos + n)
                midi.addEvent (meta.getMessage(), meta.samplePosition - pos);

        engine.process (blockBuffer, midi);

        for (int ch = 0; ch < 2; ++ch)
            out.copyFrom (ch, pos, blockBuffer, ch, 0, n);

        peak = std::max (peak, blockBuffer.getMagnitude (0, n));
    }

    const auto r1 = juce::Time::getMillisecondCounterHiRes();
    std::cout << "Rendered 16 s in " << juce::String ((r1 - r0) / 1000.0, 2) << " s, peak "
              << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dBFS\n";

    outFile.deleteFile();
    juce::WavAudioFormat wav;
    auto stream = outFile.createOutputStream();
    if (stream == nullptr)
    {
        std::cerr << "Can't write " << outFile.getFullPathName() << "\n";
        return 1;
    }

    std::unique_ptr<juce::OutputStream> os (stream.release());
    auto writer = wav.createWriterFor (os,
                                       juce::AudioFormatWriterOptions{}
                                           .withSampleRate (sr)
                                           .withNumChannels (2)
                                           .withBitsPerSample (24));
    if (writer == nullptr)
    {
        std::cerr << "Can't create WAV writer\n";
        return 1;
    }

    writer->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    std::cout << "Wrote " << outFile.getFullPathName() << "\n";
    return 0;
}
