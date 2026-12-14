# Pianospace

A free, open-source sampled piano plug-in (VST3, AU and standalone app) for macOS, with two instruments:

- **Grand Piano**: the [Salamander Grand Piano V3](https://github.com/sfzinstruments/SalamanderGrandPiano), a Yamaha C5 recorded by Alexander Holm
- **Rhodes**: [jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d), Jeff Learman's 1977 Rhodes Mark I Stage 73

Built with [JUCE](https://juce.com). It runs natively on Apple Silicon and Intel Macs, and works in Ableton Live 12 and other hosts.

![Pianospace grand piano](docs/screenshot.png)

![Pianospace Rhodes](docs/screenshot-rhodes.png)

## Features

**Both instruments**
- Switch instruments from the header. The choice is saved with your Live set.
- Sustain pedal, with re-struck notes cutting off their earlier ring
- Tone shelf, room reverb, release time and velocity response controls

**Grand Piano**
- 30 sampled notes (one every minor third), each spread across its neighbouring keys
- 4, 8 or all 16 recorded velocity layers, so you can trade detail for memory
- Undamped top octave, as on a real piano (the highest keys keep ringing after you let go)
- Key-release noise from the original recordings

**Rhodes**
- 5 velocity layers, from soft bell tones up to the recorded bark
- Stereo samples with a gentle chorus spread built in
- **Drive**: a 2x-oversampled amp stage. Loud notes break up first, and the level stays even as you turn it up.
- **Stereo tremolo**: the Suitcase-style auto-pan, with rate and depth
- Plays across all 88 keys (the lowest and highest samples stretch to cover the ends)

## Install

1. Download the latest build:
   - From **Releases** (tagged versions), or
   - From **Actions → Build macOS → latest run → Artifacts**. The artifact downloads as a zip that contains `Pianospace-macOS.zip`. Unzip both.
2. Follow `INSTALL.txt` in the zip. In short:
   - Copy `Pianospace.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.
   - Copy `Pianospace.component` to `~/Library/Audio/Plug-Ins/Components/`.
   - Clear the download quarantine. These builds aren't notarised, so macOS blocks them until you do:
     ```sh
     xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Pianospace.vst3 ~/Library/Audio/Plug-Ins/Components/Pianospace.component
     ```
3. Get the samples (below).
4. In Ableton Live: open **Settings → Plug-Ins**, turn on the VST3 and/or AU options, then click **Rescan**.

## Getting the samples

The recordings aren't stored in this repo. Download them once with:

```sh
./scripts/get-samples.sh            # both instruments, about 900 MB
./scripts/get-samples.sh grand      # grand only, about 800 MB
./scripts/get-samples.sh rhodes     # Rhodes only, about 90 MB
```

They go into `~/Music/Pianospace/SalamanderGrandPiano` and `~/Music/Pianospace/jRhodes3d`, where Pianospace looks by default. To keep them somewhere else, run `./scripts/get-samples.sh all /path/to/folder`, then click **Samples folder...** in the plug-in for each instrument. Each instrument remembers its own folder.

You can also download either sfzinstruments repo ([grand](https://github.com/sfzinstruments/SalamanderGrandPiano), [Rhodes](https://github.com/sfzinstruments/jlearman.jRhodes3d)) as a zip and point Pianospace at the unzipped folder.

### Memory

| Instrument / setting | Velocity layers | Approx. memory |
|----------------------|-----------------|----------------|
| Grand: Light         | 4               | 250 MB         |
| Grand: Standard      | 8               | 500 MB         |
| Grand: Full          | 16              | 1 GB           |
| Rhodes               | 5               | 150 MB         |

Only the selected instrument is loaded. Samples are held in memory as 16-bit audio, and each note's near-silent tail is trimmed.

## Controls

| Control   | What it does |
|-----------|--------------|
| Volume    | Output level |
| Tone      | High shelf at 2.5 kHz, up to ±9 dB |
| Dynamics  | How much velocity changes loudness. The layers already change the timbre, so this mainly sets how wide the level range feels. |
| Release   | How quickly notes stop after the key (or pedal) comes up. At its default, each instrument uses its own natural release times. |
| Key Noise | *Grand only.* Level of the key-release clunk. 50% matches the recording. |
| Drive     | *Rhodes only.* Amp saturation. Low settings only colour the loudest notes; high settings growl. |
| Trem Rate | *Rhodes only.* Tremolo speed, 0.5 to 10 Hz |
| Trem Depth| *Rhodes only.* How far the sound swings between left and right. 0% turns the tremolo off. |
| Room      | Built-in reverb amount |

## Building from source

Requirements: CMake 3.22+, Xcode command-line tools (macOS), and git. JUCE is downloaded automatically.

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --parallel
```

The plug-ins end up in `build/Pianospace_artefacts/Release/`. Add `-DPIANOSPACE_COPY_AFTER_BUILD=ON` to copy them into your user plug-in folders automatically.

Every push to `main` builds a universal binary on GitHub Actions and validates it with `auval` and [pluginval](https://github.com/Tracktion/pluginval). Push a tag like `v0.1.0` to publish a release.

### Render test

`-DPIANOSPACE_BUILD_TOOLS=ON` also builds `PianospaceRender`, which plays a short test passage through the engine and writes a WAV file. It's handy for checking changes without opening a DAW:

```sh
build/PianospaceRender_artefacts/Release/PianospaceRender ~/Music/Pianospace/SalamanderGrandPiano test.wav grand standard
build/PianospaceRender_artefacts/Release/PianospaceRender ~/Music/Pianospace/jRhodes3d rhodes.wav rhodes drive=0.6 tremdepth=0.5
```

## Project layout

```
Source/
  Engine/
    SalamanderMap.h      key and velocity map for the grand
    RhodesMap.h          where the Rhodes samples and mapping live
    SfzReader.*          minimal SFZ reader (used for the Rhodes mapping)
    SampleLoader.*       parallel FLAC decoding, trimming, 16-bit storage
    PianoEngine.*        voices, key noise, drive, tremolo, tone shelf, reverb
  PluginProcessor.*      parameters, state, background loading
  PluginEditor.*         UI
  PianospaceLookAndFeel.h
Tools/RenderTest.cpp     offline render tool
scripts/get-samples.sh   sample downloader
```

## Roadmap ideas

- String resonance and pedal noise layers (included in the sample set but not used yet)
- Stream samples from disk so the Full setting uses less memory
- A Windows build
- Velocity crossfades for the Rhodes (the sample set includes a crossfaded mapping)
- More instruments: the SFZ reader makes simple SFZ sample sets easy to add

## License and credits

- **Code:** [GNU AGPLv3](LICENSE). JUCE is used under its AGPLv3 open-source licence, which requires the plug-in's source to be under a compatible licence.
- **Grand piano samples:** Salamander Grand Piano V3 by Alexander Holm, [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). SFZ remap by kinwie / [sfzinstruments](https://github.com/sfzinstruments/SalamanderGrandPiano).
- **Rhodes samples:** jRhodes3d by Jeff Learman, from [github.com/sfzinstruments/jlearman.jRhodes3d](https://github.com/sfzinstruments/jlearman.jRhodes3d). Licensed [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) for distribution, and free to use in your music with no attribution needed.
- Samples aren't included in this repository; `scripts/get-samples.sh` downloads them from their sources.
- VST is a trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc.
