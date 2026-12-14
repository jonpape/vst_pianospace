#pragma once

// Location of the jRhodes3d sample set (1977 Rhodes Mark I Stage 73,
// sampled by Jeff Learman, CC BY 4.0).
// https://github.com/sfzinstruments/jlearman.jRhodes3d
//
// The set ships several SFZ mappings. Pianospace reads the stereo one
// without velocity crossfades: its five velocity layers switch cleanly,
// avoiding the phasing that crossfades cause on low notes. The key range
// is widened to the full 88 keys so any controller works.

namespace pianospace::rhodes
{
    inline constexpr const char* sampleSubfolder = "jRhodes3d-st";
    inline constexpr const char* mappingFile = "_jRhodes3d-st-no-xfade-flac.sfz";

    inline constexpr int lowestKey = 21;
    inline constexpr int highestKey = 108;
}
