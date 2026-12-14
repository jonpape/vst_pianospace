#pragma once

#include <juce_core/juce_core.h>
#include <vector>

namespace pianospace
{

// A minimal SFZ reader: enough to read key/velocity mappings from simple
// instruments. Handles <global>, <master>, <group> and <region> headers,
// comments, and these opcodes: sample, lokey, hikey, key, pitch_keycenter,
// lovel, hivel, ampeg_release, volume, default_path. Everything else is
// ignored.
struct SfzRegion
{
    juce::String sample;    // path relative to the .sfz file
    int loKey = 0, hiKey = 127;
    int loVel = 1, hiVel = 127;
    int rootKey = 60;
    float releaseSec = 0.0f;
    float volumeDb = 0.0f;
};

class SfzReader
{
public:
    // Parses a note name ("C4", "Db2", "F#1") or MIDI number. C4 = 60.
    // Returns -1 if it can't be read.
    static int parseKey (const juce::String& text);

    static std::vector<SfzRegion> parse (const juce::String& sfzText);
    static std::vector<SfzRegion> parseFile (const juce::File& file);
};

} // namespace pianospace
