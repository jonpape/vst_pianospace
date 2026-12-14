#pragma once

#include <array>

// Key and velocity map for the Salamander Grand Piano V3 sample set
// (Yamaha C5, recorded by Alexander Holm, CC-BY 3.0).
//
// The piano is sampled every minor third from A0, at 16 velocity layers.
// File names look like "C4v8.flac" (note, then velocity layer 1-16).
// Key-release noises are "rel1.flac" ... "rel88.flac" for MIDI keys 21-108.
//
// These ranges follow the sfzinstruments remap of the set
// (https://github.com/sfzinstruments/SalamanderGrandPiano).

namespace pianospace::salamander
{

struct Region
{
    const char* name;           // file-name prefix, e.g. "D#3"
    int loKey;                  // lowest MIDI key this sample covers
    int hiKey;                  // highest MIDI key this sample covers
    int rootKey;                // MIDI key the sample was recorded at
    float undampedReleaseSec;   // > 0 for the top keys, which have no dampers
};

inline constexpr std::array<Region, 30> regions {{
    { "A0",  21,  22,  21, 0.0f },
    { "C1",  23,  25,  24, 0.0f },
    { "D#1", 26,  28,  27, 0.0f },
    { "F#1", 29,  31,  30, 0.0f },
    { "A1",  32,  34,  33, 0.0f },
    { "C2",  35,  37,  36, 0.0f },
    { "D#2", 38,  40,  39, 0.0f },
    { "F#2", 41,  43,  42, 0.0f },
    { "A2",  44,  46,  45, 0.0f },
    { "C3",  47,  49,  48, 0.0f },
    { "D#3", 50,  52,  51, 0.0f },
    { "F#3", 53,  55,  54, 0.0f },
    { "A3",  56,  58,  57, 0.0f },
    { "C4",  59,  61,  60, 0.0f },
    { "D#4", 62,  64,  63, 0.0f },
    { "F#4", 65,  67,  66, 0.0f },
    { "A4",  68,  70,  69, 0.0f },
    { "C5",  71,  73,  72, 0.0f },
    { "D#5", 74,  76,  75, 0.0f },
    { "F#5", 77,  79,  78, 0.0f },
    { "A5",  80,  82,  81, 0.0f },
    { "C6",  83,  85,  84, 0.0f },
    { "D#6", 86,  88,  87, 0.0f },
    { "F#6", 89,  91,  90, 3.0f },
    { "A6",  92,  94,  93, 3.0f },
    { "C7",  95,  97,  96, 4.0f },
    { "D#7", 98,  100, 99, 4.0f },
    { "F#7", 101, 103, 102, 4.0f },
    { "A7",  104, 106, 105, 4.0f },
    { "C8",  107, 108, 108, 4.0f },
}};

inline constexpr int numLayers = 16;

// Highest MIDI velocity covered by each layer (layer 1 = index 0).
inline constexpr std::array<int, numLayers> layerHiVelocity {
    26, 34, 36, 43, 46, 50, 56, 64, 72, 80, 88, 96, 104, 112, 120, 127
};

inline constexpr int lowestKey = 21;
inline constexpr int highestKey = 108;

// A file that must exist for a folder to count as a Salamander sample folder.
inline constexpr const char* probeFile = "C4v8.flac";

} // namespace pianospace::salamander
