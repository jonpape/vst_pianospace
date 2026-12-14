#include "PianoEngine.h"

#include <cmath>

namespace pianospace
{

namespace
{
    // 4-point, 3rd-order Hermite interpolation.
    inline float hermite (float xm1, float x0, float x1, float x2, float t) noexcept
    {
        const float c = (x1 - xm1) * 0.5f;
        const float v = x0 - x1;
        const float w = c + v;
        const float a = w + v + (x2 - x0) * 0.5f;
        const float bNeg = w + a;
        return (((a * t) - bNeg) * t + c) * t + x0;
    }

    // Velocity curve: blend between "all notes equal" and a squared
    // velocity response. The layers already carry the piano's natural
    // dynamics, so this only shapes level within and across layers.
    inline float velocityGain (float velocity01, float dynamics) noexcept
    {
        return (1.0f - dynamics) + dynamics * velocity01 * velocity01;
    }

    constexpr float pcmScale = 1.0f / 32768.0f;
    constexpr float headroom = 0.25f; // about -12 dB: the samples are normalised hot, so this leaves room for chords
}

//==============================================================================
class PianoEngine::Voice : public juce::SynthesiserVoice
{
public:
    explicit Voice (const EngineParams& p) : params (p) {}

    bool canPlaySound (juce::SynthesiserSound* s) override
    {
        return dynamic_cast<InstrumentSound*> (s) != nullptr;
    }

    void startNote (int midiNote, float velocity, juce::SynthesiserSound* s, int) override
    {
        auto* sound = static_cast<InstrumentSound*> (s);
        const int vel = juce::jlimit (1, 127, juce::roundToInt (velocity * 127.0f));

        const auto* region = sound->findRegion (midiNote, vel);
        sample = region != nullptr ? region->sample : nullptr;

        if (sample == nullptr || sample->numFrames < 4)
        {
            sample = nullptr;
            clearCurrentNote();
            return;
        }

        const double semitones = midiNote - region->rootKey;
        increment = std::pow (2.0, semitones / 12.0) * sample->sampleRate / getSampleRate();
        position = 0.0;
        gain = velocityGain (velocity, params.dynamics) * region->gain * headroom;

        // The Release knob scales each region's own release time; its default
        // (0.35 s) plays them as mapped. Undamped keys ring at least as long
        // as they would on the real instrument.
        const float scaled = region->releaseSec * (params.release / 0.35f);
        const float release = region->undamped ? std::max (region->releaseSec, params.release)
                                               : juce::jlimit (0.02f, 10.0f, scaled);

        adsr.setSampleRate (getSampleRate());
        adsr.setParameters ({ 0.001f, 0.0f, 1.0f, release });
        adsr.reset();
        adsr.noteOn();
    }

    void stopNote (float, bool allowTailOff) override
    {
        if (allowTailOff)
        {
            adsr.noteOff();
        }
        else
        {
            adsr.reset();
            finish();
        }
    }

    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}

    using juce::SynthesiserVoice::renderNextBlock;

    void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override
    {
        if (sample == nullptr)
            return;

        float* left = out.getWritePointer (0, start);
        float* right = out.getNumChannels() > 1 ? out.getWritePointer (1, start) : nullptr;

        const int16_t* pcm = sample->pcm.data();
        const int n = sample->numFrames;

        auto at = [pcm, n] (int index, int ch) noexcept -> float
        {
            index = index < 0 ? 0 : (index >= n ? n - 1 : index);
            return (float) pcm[index * 2 + ch];
        };

        for (int i = 0; i < num; ++i)
        {
            const int i0 = (int) position;

            if (i0 >= n - 1)
            {
                finish();
                return;
            }

            const float t = (float) (position - i0);
            const float l = hermite (at (i0 - 1, 0), at (i0, 0), at (i0 + 1, 0), at (i0 + 2, 0), t);
            const float r = hermite (at (i0 - 1, 1), at (i0, 1), at (i0 + 1, 1), at (i0 + 2, 1), t);

            const float g = adsr.getNextSample() * gain * pcmScale;

            if (right != nullptr)
            {
                left[i] += l * g;
                right[i] += r * g;
            }
            else
            {
                left[i] += 0.5f * (l + r) * g;
            }

            position += increment;

            if (! adsr.isActive())
            {
                finish();
                return;
            }
        }
    }

private:
    void finish()
    {
        sample = nullptr;
        clearCurrentNote();
    }

    const EngineParams& params;
    SampleData::Ptr sample;
    double position = 0.0, increment = 1.0;
    float gain = 1.0f;
    juce::ADSR adsr;
};

//==============================================================================
void PianoEngine::Shelf::setHighShelf (double sr, double freq, float gainDb)
{
    // RBJ cookbook high shelf, slope S = 1.
    const double A = std::pow (10.0, gainDb / 40.0);
    const double w0 = juce::MathConstants<double>::twoPi * freq / sr;
    const double cosw = std::cos (w0), sinw = std::sin (w0);
    const double alpha = sinw / 2.0 * std::sqrt (2.0);
    const double sqA = 2.0 * std::sqrt (A) * alpha;

    const double nb0 = A * ((A + 1) + (A - 1) * cosw + sqA);
    const double nb1 = -2 * A * ((A - 1) + (A + 1) * cosw);
    const double nb2 = A * ((A + 1) + (A - 1) * cosw - sqA);
    const double na0 = (A + 1) - (A - 1) * cosw + sqA;
    const double na1 = 2 * ((A - 1) - (A + 1) * cosw);
    const double na2 = (A + 1) - (A - 1) * cosw - sqA;

    b0 = (float) (nb0 / na0);
    b1 = (float) (nb1 / na0);
    b2 = (float) (nb2 / na0);
    a1 = (float) (na1 / na0);
    a2 = (float) (na2 / na0);
}

//==============================================================================
PianoEngine::PianoEngine()
{
    for (int i = 0; i < numVoices; ++i)
        synth.addVoice (new Voice (params));

    synth.setNoteStealingEnabled (true);
}

PianoEngine::~PianoEngine() = default;

void PianoEngine::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    synth.setCurrentPlaybackSampleRate (sampleRate);

    reverb.setSampleRate (sampleRate);
    reverb.reset();

    shelf.reset();
    currentToneDb = 1000.0f; // force recalculation

    outputGain.reset (sampleRate, 0.05);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (params.volumeDb));

    for (auto& p : noisePlayers)
        p.sample = nullptr;

    // Rhodes amp: 2x oversampled saturation to keep aliasing down.
    oversampler = std::make_unique<juce::dsp::Oversampling<float>> (
        2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, false);
    oversampler->initProcessing ((size_t) maxBlockSize);
    oversampler->reset();
    latencySamples = juce::roundToInt (oversampler->getLatencyInSamples());

    driveAmount.reset (sampleRate * 2.0, 0.05);
    driveAmount.setCurrentAndTargetValue (params.drive);
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0f;

    tremDepth.reset (sampleRate, 0.05);
    tremDepth.setCurrentAndTargetValue (params.tremDepth);
    tremPhase = 0.0;
}

void PianoEngine::installSamples (std::unique_ptr<SampleSet> newSet)
{
    std::unique_ptr<SampleSet> old;

    {
        // Stop everything first so voices drop their references to the old
        // samples here, not on the audio thread.
        synth.allNotesOff (0, false);

        const juce::ScopedLock sl (setLock);

        for (auto& p : noisePlayers)
            p.sample = nullptr;

        synth.clearSounds();

        if (newSet != nullptr)
        {
            synth.addSound (newSet->sound.get());
            instrument = newSet->instrument;
        }

        old = std::move (sampleSet);
        sampleSet = std::move (newSet);
        samplesReady = sampleSet != nullptr;
    }

    // `old` is freed here, outside the lock and off the audio thread.
}

void PianoEngine::allNotesOff()
{
    synth.allNotesOff (0, false);
}

void PianoEngine::triggerKeyNoise (int key, int sampleOffset)
{
    if (params.keyNoise <= 0.0f || key < 0 || key > 127 || sampleSet == nullptr)
        return;

    auto& noise = sampleSet->releaseNoise[(size_t) key];
    if (noise == nullptr)
        return;

    // Pick a free player, or steal the one closest to finishing.
    NoisePlayer* target = nullptr;
    double mostProgress = -1.0;

    for (auto& p : noisePlayers)
    {
        if (p.sample == nullptr)
        {
            target = &p;
            break;
        }

        const double progress = p.position / (double) p.sample->numFrames;
        if (progress > mostProgress)
        {
            mostProgress = progress;
            target = &p;
        }
    }

    const float vel = (float) juce::jmax (1, lastVelocity[(size_t) key]) / 127.0f;

    // The recordings are loud relative to the notes; -37 dB matches the
    // reference SFZ mapping at the knob's centre position.
    const float level = juce::Decibels::decibelsToGain (-37.0f) * params.keyNoise * 2.0f;

    target->sample = noise;
    target->position = 0.0;
    target->increment = noise->sampleRate / sampleRate;
    target->gain = level * (0.18f + 0.82f * vel * vel) * headroom;
    target->startOffset = sampleOffset;
}

void PianoEngine::renderKeyNoise (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    for (auto& p : noisePlayers)
    {
        if (p.sample == nullptr)
            continue;

        const int16_t* pcm = p.sample->pcm.data();
        const int n = p.sample->numFrames;

        for (int i = p.startOffset; i < numSamples; ++i)
        {
            const int i0 = (int) p.position;
            if (i0 >= n - 1)
            {
                p.sample = nullptr;
                break;
            }

            const float t = (float) (p.position - i0);
            const float l = pcm[i0 * 2] + t * (pcm[(i0 + 1) * 2] - pcm[i0 * 2]);
            const float r = pcm[i0 * 2 + 1] + t * (pcm[(i0 + 1) * 2 + 1] - pcm[i0 * 2 + 1]);
            const float g = p.gain * pcmScale;

            if (right != nullptr)
            {
                left[i] += l * g;
                right[i] += r * g;
            }
            else
            {
                left[i] += 0.5f * (l + r) * g;
            }

            p.position += p.increment;
        }

        p.startOffset = 0;
    }
}

void PianoEngine::processDrive (juce::AudioBuffer<float>& buffer)
{
    if (oversampler == nullptr)
        return;

    driveAmount.setTargetValue (params.drive);

    juce::dsp::AudioBlock<float> block (buffer);
    auto up = oversampler->processSamplesUp (block);

    const int numChannels = (int) up.getNumChannels();
    const int numSamples = (int) up.getNumSamples();

    // Asymmetric tanh: the small bias adds the even harmonics that give a
    // Rhodes its bark when you dig in. Normalised so quiet playing passes
    // through at unity gain and only loud notes saturate.
    constexpr float bias = 0.2f;
    const float tb = std::tanh (bias);
    const float slope = 1.0f - tb * tb;

    for (int i = 0; i < numSamples; ++i)
    {
        const float d = driveAmount.getNextValue();
        const float g = juce::Decibels::decibelsToGain (d * 30.0f);  // up to +30 dB into the "amp"
        // Make-up gain fitted to keep RMS level steady as drive rises
        // (measured on the Rhodes samples: ~0 dB at 20%, ~10 dB at 100%).
        const float makeup = juce::Decibels::decibelsToGain (9.7f * std::pow (d, 2.6f));
        const float norm = makeup / (g * slope);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = up.getChannelPointer ((size_t) ch);
            data[i] = (std::tanh (g * data[i] + bias) - tb) * norm;
        }
    }

    oversampler->processSamplesDown (block);

    // DC blocker (~10 Hz) for the offset the asymmetry introduces.
    const float r = 1.0f - (float) (juce::MathConstants<double>::twoPi * 10.0 / sampleRate);
    for (int ch = 0; ch < std::min (2, buffer.getNumChannels()); ++ch)
    {
        auto* data = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float x = data[i];
            const float y = x - dcX[ch] + r * dcY[ch];
            dcX[ch] = x;
            dcY[ch] = y;
            data[i] = y;
        }
    }
}

void PianoEngine::processTremolo (juce::AudioBuffer<float>& buffer)
{
    tremDepth.setTargetValue (params.tremDepth);

    if (! tremDepth.isSmoothing() && tremDepth.getTargetValue() < 0.001f)
        return;

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);
    const double inc = juce::MathConstants<double>::twoPi * params.tremRate / sampleRate;

    // Auto-pan: the sound swings between the speakers, as on a Suitcase Rhodes.
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        const float depth = tremDepth.getNextValue();
        const float s = (float) std::sin (tremPhase);
        left[i]  *= 1.0f - depth * 0.5f * (1.0f + s);
        right[i] *= 1.0f - depth * 0.5f * (1.0f - s);

        tremPhase += inc;
        if (tremPhase > juce::MathConstants<double>::twoPi)
            tremPhase -= juce::MathConstants<double>::twoPi;
    }
}

void PianoEngine::process (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    buffer.clear();
    const int numSamples = buffer.getNumSamples();

    // Notes
    synth.renderNextBlock (buffer, midi, 0, numSamples);

    // Key-release noise
    {
        const juce::ScopedTryLock sl (setLock);

        if (sl.isLocked() && sampleSet != nullptr)
        {
            for (const auto meta : midi)
            {
                const auto msg = meta.getMessage();

                if (msg.isNoteOn())
                    lastVelocity[(size_t) msg.getNoteNumber()] = msg.getVelocity();
                else if (msg.isNoteOff())
                    triggerKeyNoise (msg.getNoteNumber(), meta.samplePosition);
            }

            renderKeyNoise (buffer);
        }
    }

    // Rhodes amp: drive, then the suitcase-style stereo tremolo
    if (instrument.load() == Instrument::rhodes)
    {
        processDrive (buffer);

        if (buffer.getNumChannels() >= 2)
            processTremolo (buffer);
    }

    if (buffer.getNumChannels() < 2)
    {
        outputGain.setTargetValue (juce::Decibels::decibelsToGain (params.volumeDb));
        outputGain.applyGain (buffer, numSamples);
        return;
    }

    // Tone
    const float toneDb = params.tone * 9.0f;
    if (std::abs (toneDb - currentToneDb) > 0.01f)
    {
        shelf.setHighShelf (sampleRate, 2500.0, toneDb);
        currentToneDb = toneDb;
    }

    if (std::abs (toneDb) > 0.01f)
    {
        float* l = buffer.getWritePointer (0);
        float* r = buffer.getWritePointer (1);
        for (int i = 0; i < numSamples; ++i)
        {
            l[i] = shelf.process (l[i], 0);
            r[i] = shelf.process (r[i], 1);
        }
    }

    // Room
    if (params.room > 0.001f)
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = 0.62f;
        rp.damping = 0.45f;
        rp.width = 1.0f;
        rp.wetLevel = params.room * 0.45f;
        rp.dryLevel = 1.0f - params.room * 0.25f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);
        reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), numSamples);
    }

    // Volume
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (params.volumeDb));
    outputGain.applyGain (buffer, numSamples);
}

} // namespace pianospace
