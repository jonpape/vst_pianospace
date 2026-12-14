#include "SfzReader.h"

#include <map>

namespace pianospace
{

int SfzReader::parseKey (const juce::String& raw)
{
    const auto text = raw.trim();
    if (text.isEmpty())
        return -1;

    if (text.containsOnly ("0123456789"))
        return juce::jlimit (0, 127, text.getIntValue());

    static const int semis[] = { 9, 11, 0, 2, 4, 5, 7 }; // a b c d e f g
    const auto letter = juce::CharacterFunctions::toLowerCase (text[0]);
    if (letter < 'a' || letter > 'g')
        return -1;

    int note = semis[letter - 'a'];
    int i = 1;

    if (text[i] == '#') { ++note; ++i; }
    else if (text[i] == 'b') { --note; ++i; }

    const auto octaveText = text.substring (i);
    if (octaveText.isEmpty() || ! octaveText.containsOnly ("-0123456789"))
        return -1;

    const int midi = (octaveText.getIntValue() + 1) * 12 + note;
    return (midi >= 0 && midi <= 127) ? midi : -1;
}

namespace
{
    using Opcodes = std::map<juce::String, juce::String>;

    // Split "key=value key2=value two" into opcodes. Values may contain
    // spaces (sample paths), so a value runs until the next "word=".
    void readOpcodes (const juce::String& text, Opcodes& into)
    {
        auto tokens = juce::StringArray::fromTokens (text, " \t", "");
        tokens.removeEmptyStrings();

        juce::String key, value;

        auto flush = [&]
        {
            if (key.isNotEmpty())
                into[key] = value.trim();
            key = {};
            value = {};
        };

        for (const auto& token : tokens)
        {
            const int eq = token.indexOfChar ('=');

            if (eq > 0)
            {
                flush();
                key = token.substring (0, eq).trim();
                value = token.substring (eq + 1);
            }
            else if (key.isNotEmpty())
            {
                value << " " << token;
            }
        }

        flush();
    }

    SfzRegion makeRegion (const Opcodes& o, const juce::String& defaultPath)
    {
        SfzRegion r;

        auto get = [&] (const char* name) -> juce::String
        {
            auto it = o.find (name);
            return it != o.end() ? it->second : juce::String();
        };

        r.sample = (defaultPath + get ("sample")).replaceCharacter ('\\', '/');

        if (const auto k = SfzReader::parseKey (get ("key")); k >= 0)
            r.loKey = r.hiKey = r.rootKey = k;

        if (const auto k = SfzReader::parseKey (get ("lokey")); k >= 0)            r.loKey = k;
        if (const auto k = SfzReader::parseKey (get ("hikey")); k >= 0)            r.hiKey = k;
        if (const auto k = SfzReader::parseKey (get ("pitch_keycenter")); k >= 0)  r.rootKey = k;

        if (const auto v = get ("lovel"); v.isNotEmpty())          r.loVel = juce::jlimit (0, 127, v.getIntValue());
        if (const auto v = get ("hivel"); v.isNotEmpty())          r.hiVel = juce::jlimit (0, 127, v.getIntValue());
        if (const auto v = get ("ampeg_release"); v.isNotEmpty())  r.releaseSec = v.getFloatValue();
        if (const auto v = get ("volume"); v.isNotEmpty())         r.volumeDb = v.getFloatValue();

        return r;
    }
}

std::vector<SfzRegion> SfzReader::parse (const juce::String& sfzText)
{
    std::vector<SfzRegion> regions;

    Opcodes global, master, group, region;
    Opcodes* current = nullptr;
    juce::String defaultPath;
    bool inRegion = false;

    auto finishRegion = [&]
    {
        if (! inRegion)
            return;

        Opcodes merged = global;
        for (auto& kv : master) merged[kv.first] = kv.second;
        for (auto& kv : group)  merged[kv.first] = kv.second;
        for (auto& kv : region) merged[kv.first] = kv.second;

        if (merged.count ("sample") > 0)
            regions.push_back (makeRegion (merged, defaultPath));

        region.clear();
        inRegion = false;
    };

    for (auto line : juce::StringArray::fromLines (sfzText))
    {
        // Strip comments.
        const int comment = line.indexOf ("//");
        if (comment >= 0)
            line = line.substring (0, comment);

        // A line can hold several headers and opcodes: split at each '<'.
        int pos = 0;
        while (pos < line.length())
        {
            const int open = line.indexOfChar (pos, '<');
            const auto chunkEnd = open < 0 ? line.length() : open;

            if (chunkEnd > pos)
            {
                Opcodes parsed;
                readOpcodes (line.substring (pos, chunkEnd), parsed);

                for (auto& kv : parsed)
                {
                    if (kv.first == "default_path")      // usually under <control>
                        defaultPath = kv.second;
                    else if (current != nullptr)
                        (*current)[kv.first] = kv.second;
                }
            }

            if (open < 0)
                break;

            const int close = line.indexOfChar (open, '>');
            if (close < 0)
                break;

            const auto header = line.substring (open + 1, close).trim().toLowerCase();
            finishRegion();

            if (header == "global")       { global.clear(); master.clear(); group.clear(); current = &global; }
            else if (header == "master")  { master.clear(); group.clear(); current = &master; }
            else if (header == "group")   { group.clear(); current = &group; }
            else if (header == "region")  { region.clear(); inRegion = true; current = &region; }
            else                          { current = nullptr; } // <control>, <curve>, etc.

            pos = close + 1;
        }
    }

    finishRegion();
    return regions;
}

std::vector<SfzRegion> SfzReader::parseFile (const juce::File& file)
{
    return parse (file.loadFileAsString());
}

} // namespace pianospace
