# Pianospace

A free, open-source sampled grand piano plug-in (VST3, AU and standalone app) for macOS. Built with [JUCE](https://juce.com), it plays the [Salamander Grand Piano V3](https://github.com/sfzinstruments/SalamanderGrandPiano), a Yamaha C5 recorded by Alexander Holm.

It runs natively on Apple Silicon and Intel Macs, and works in Ableton Live 12 and other hosts.

![Pianospace](docs/screenshot.png)

## Features

- 30 sampled notes (one every minor third), each spread across its neighbouring keys
- 4, 8 or all 16 recorded velocity layers, so you can trade detail for memory
- Sustain pedal, with re-struck notes cutting off their earlier ring
- Undamped top octave, as on a real piano (the highest keys keep ringing after you let go)
- Key-release noise from the original recordings
- Tone shelf, room reverb, release time and velocity response controls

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

The piano recordings aren't stored in this repo. Download them once with:

```sh
./scripts/get-samples.sh
```

That puts about 800 MB in `~/Music/Pianospace/SalamanderGrandPiano`, where Pianospace looks by default. To keep the samples somewhere else, pass that folder to the script, then click **Samples folder...** in the plug-in and pick it.

You can also download the [sfzinstruments repo](https://github.com/sfzinstruments/SalamanderGrandPiano) as a zip and point Pianospace at the unzipped folder.

### Quality and memory

| Setting  | Velocity layers | Approx. memory |
|----------|-----------------|----------------|
| Light    | 4               | 250 MB         |
| Standard | 8               | 500 MB         |
| Full     | 16              | 1 GB           |

The setting is saved with your Live set. Samples are held in memory as 16-bit audio, and each note's near-silent tail is trimmed.

## Controls

| Control   | What it does |
|-----------|--------------|
| Volume    | Output level |
| Tone      | High shelf at 2.5 kHz, up to ±9 dB |
| Dynamics  | How much velocity changes loudness. The layers already change the timbre, so this mainly sets how wide the level range feels. |
| Release   | How quickly notes stop after the key (or pedal) comes up |
| Key Noise | Level of the key-release clunk. 50% matches the recording. |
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
build/PianospaceRender_artefacts/Release/PianospaceRender ~/Music/Pianospace/SalamanderGrandPiano test.wav standard
```

## Project layout

```
Source/
  Engine/
    SalamanderMap.h      key and velocity map for the sample set
    SampleLoader.*       parallel FLAC decoding, trimming, 16-bit storage
    PianoEngine.*        voices, key noise, tone shelf, reverb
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
- An electric piano, if openly licensed samples turn up

## License and credits

- **Code:** [GNU AGPLv3](LICENSE). JUCE is used under its AGPLv3 open-source licence, which requires the plug-in's source to be under a compatible licence.
- **Samples:** Salamander Grand Piano V3 by Alexander Holm, [CC-BY 3.0](https://creativecommons.org/licenses/by/3.0/). SFZ remap by kinwie / [sfzinstruments](https://github.com/sfzinstruments/SalamanderGrandPiano). Samples aren't included in this repository.
- VST is a trademark of Steinberg Media Technologies GmbH. Audio Units is a trademark of Apple Inc.
