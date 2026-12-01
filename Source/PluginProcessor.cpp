#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PitchDetector.h"

namespace
{
    constexpr int previewChannel = 16;

    struct VelthaSound : public juce::SynthesiserSound
    {
        explicit VelthaSound (std::shared_ptr<const SampleData> d) : data (std::move (d)) {}
        bool appliesToNote (int) override { return true; }
        bool appliesToChannel (int) override { return true; }
        std::shared_ptr<const SampleData> data;
    };

    class VelthaVoice : public juce::SynthesiserVoice
    {
    public:
        VelthaVoice (VelthaProcessor& p) : proc (p)
        {
            gain     = p.apvts.getRawParameterValue ("gain");
            attack   = p.apvts.getRawParameterValue ("attack");
            release  = p.apvts.getRawParameterValue ("release");
            tune     = p.apvts.getRawParameterValue ("tune");
            fine     = p.apvts.getRawParameterValue ("fine");
            oneShot  = p.apvts.getRawParameterValue ("oneshot");
            reverse  = p.apvts.getRawParameterValue ("reverse");
            keyTrack = p.apvts.getRawParameterValue ("keytrack");
        }

        bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<VelthaSound*> (s) != nullptr; }

        void startNote (int note, float velocity, juce::SynthesiserSound* s, int) override
        {
            auto* sound = static_cast<VelthaSound*> (s);
            data = sound->data;
            if (data == nullptr || data->buffer.getNumSamples() == 0)
            {
                clearCurrentNote();
                return;
            }

            const bool isPreview = isPlayingChannel (previewChannel);
            const float root = proc.getRootMidi();
            const float played = (isPreview || keyTrack->load() < 0.5f) ? root : (float) note;
            const float semis = played - root + tune->load() + fine->load() / 100.0f;

            const double ratio = std::pow (2.0, semis / 12.0) * data->sampleRate / getSampleRate();
            backwards = reverse->load() > 0.5f;
            step = backwards ? -ratio : ratio;
            pos = backwards ? (double) data->buffer.getNumSamples() - 1.0 : 0.0;
            level = velocity * juce::Decibels::decibelsToGain (gain->load());
            sustainless = isPreview || oneShot->load() > 0.5f;

            env.setSampleRate (getSampleRate());
            env.setParameters ({ attack->load() / 1000.0f, 0.0f, 1.0f, juce::jmax (0.005f, release->load() / 1000.0f) });
            env.noteOn();
        }

        void stopNote (float, bool allowTailOff) override
        {
            if (! allowTailOff)
            {
                env.reset();
                clearCurrentNote();
                data.reset();
            }
            else if (! sustainless)
            {
                env.noteOff();
            }
        }

        void pitchWheelMoved (int) override {}
        void controllerMoved (int, int) override {}

        using juce::SynthesiserVoice::renderNextBlock;

        void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override
        {
            if (data == nullptr || ! isVoiceActive())
                return;

            const auto& buf = data->buffer;
            const int len = buf.getNumSamples();
            const auto* inL = buf.getReadPointer (0);
            const auto* inR = buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0);
            auto* outL = out.getWritePointer (0);
            auto* outR = out.getNumChannels() > 1 ? out.getWritePointer (1) : nullptr;

            for (int i = start; i < start + num; ++i)
            {
                const int i0 = (int) pos;
                if (pos < 0.0 || i0 >= len - 1)
                {
                    finish();
                    return;
                }

                const float frac = (float) (pos - i0);
                const float l = inL[i0] + frac * (inL[i0 + 1] - inL[i0]);
                const float r = inR[i0] + frac * (inR[i0 + 1] - inR[i0]);
                const float e = env.getNextSample() * level;

                if (outR != nullptr) { outL[i] += l * e; outR[i] += r * e; }
                else                 { outL[i] += 0.5f * (l + r) * e; }

                if (! env.isActive())
                {
                    finish();
                    return;
                }
                pos += step;
            }
        }

    private:
        void finish()
        {
            env.reset();
            clearCurrentNote();
        }

        VelthaProcessor& proc;
        std::atomic<float>* gain; std::atomic<float>* attack; std::atomic<float>* release;
        std::atomic<float>* tune; std::atomic<float>* fine; std::atomic<float>* oneShot;
        std::atomic<float>* reverse; std::atomic<float>* keyTrack;

        std::shared_ptr<const SampleData> data;
        juce::ADSR env;
        double pos = 0.0, step = 1.0;
        float level = 1.0f;
        bool backwards = false, sustainless = true;
    };
}

//==============================================================================
VelthaProcessor::VelthaProcessor()
    : AudioProcessor (isFxVariant()
                        ? BusesProperties().withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                        : BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VELTHA", createLayout())
{
    formats.registerBasicFormats();
    for (int i = 0; i < 16; ++i)
        synth.addVoice (new VelthaVoice (*this));
}

VelthaProcessor::~VelthaProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout VelthaProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "gain", 1 }, "Gain",
                                                  NormalisableRange<float> (-48.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "attack", 1 }, "Attack",
                                                  NormalisableRange<float> (0.0f, 2000.0f, 0.1f, 0.3f), 1.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "release", 1 }, "Release",
                                                  NormalisableRange<float> (5.0f, 5000.0f, 0.1f, 0.3f), 80.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ms")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "tune", 1 }, "Transpose",
                                                  NormalisableRange<float> (-24.0f, 24.0f, 1.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("st")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "fine", 1 }, "Fine",
                                                  NormalisableRange<float> (-100.0f, 100.0f, 1.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("ct")));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "oneshot", 1 }, "One-shot", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "reverse", 1 }, "Reverse", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "keytrack", 1 }, "Key-track", true));

    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 1 }, "Input",
                                                  NormalisableRange<float> (-36.0f, 12.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output",
                                                  NormalisableRange<float> (-36.0f, 6.0f, 0.1f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel ("dB")));

    // Space: immersive / binaural placement
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "space", 1 }, "Space", false));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "motion", 1 }, "Motion",
                                                   StringArray { "Fixed", "Orbit", "Scatter", "Rise" }, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "azimuth", 1 }, "Angle",
                                                  NormalisableRange<float> (-180.0f, 180.0f, 1.0f), 0.0f,
                                                  AudioParameterFloatAttributes().withLabel (juce::String::fromUTF8 ("\xc2\xb0"))));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "elevation", 1 }, "Height",
                                                  NormalisableRange<float> (-45.0f, 90.0f, 1.0f), 10.0f,
                                                  AudioParameterFloatAttributes().withLabel (juce::String::fromUTF8 ("\xc2\xb0"))));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "distance", 1 }, "Distance",
                                                  NormalisableRange<float> (0.5f, 15.0f, 0.1f, 0.5f), 2.0f,
                                                  AudioParameterFloatAttributes().withLabel ("m")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "width", 1 }, "Width",
                                                  NormalisableRange<float> (0.0f, 180.0f, 1.0f), 50.0f,
                                                  AudioParameterFloatAttributes().withLabel (juce::String::fromUTF8 ("\xc2\xb0"))));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "speed", 1 }, "Speed",
                                                  NormalisableRange<float> (0.25f, 16.0f, 0.25f, 0.4f), 2.0f,
                                                  AudioParameterFloatAttributes().withLabel ("bars")));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "ambience", 1 }, "Ambience",
                                                  NormalisableRange<float> (0.0f, 100.0f, 1.0f), 35.0f,
                                                  AudioParameterFloatAttributes().withLabel ("%")));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "room", 1 }, "Room",
                                                   StringArray { "Small Room", "Medium Room", "Large Room", "Medium Hall",
                                                                 "Large Hall", "Plate", "Cathedral" }, 4));
    return l;
}

const HostProfile& VelthaProcessor::getHostProfile()
{
    if (hostProfile == nullptr)
        hostProfile = std::make_unique<HostProfile> (HostProfile::detect (wrapperType));
    return *hostProfile;
}

void VelthaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    synth.setCurrentPlaybackSampleRate (sampleRate);
    keyboardState.reset();

    const int block = juce::jmax (512, samplesPerBlock);
    wet.setSize (2, block);
    spatialOut.setSize (2, block);
    spatializer.prepare (sampleRate, block);
    spaceUsesApple.store (spatializer.isUsingApple());
}

bool VelthaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;
    // the FX version sits on an audio track: whatever comes in passes straight through
    return ! isFxVariant() || layouts.getMainInputChannelSet() == out;
}

void VelthaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    if (! isFxVariant())
        buffer.clear();   // the FX version keeps the track's own audio and adds to it
    else
        buffer.applyGain (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("input")->load()));

    juce::Optional<juce::AudioPlayHead::PositionInfo> position;
    if (auto* ph = getPlayHead())
        position = ph->getPosition();

    if (position)
    {
        if (auto bpm = position->getBpm())
            hostBpm.store (*bpm);
        if (auto ppq = position->getPpqPosition())
            hostPpq.store (*ppq);
        if (auto ts = position->getTimeSignature())
        {
            timeSigNum.store (ts->numerator);
            timeSigDen.store (ts->denominator);
        }
    }

    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    if (previewRequested.exchange (false))
    {
        synth.allNotesOff (previewChannel, false);
        midi.addEvent (juce::MidiMessage::noteOn (previewChannel, juce::jlimit (0, 127, juce::roundToInt (rootMidi.load())), 1.0f), 0);
    }

    const int n = buffer.getNumSamples();
    bool hit = false;
    for (const auto m : midi)
        if (m.getMessage().isNoteOn()) { hit = true; break; }

    // Veltha's own sound is rendered on the side, so the FX version's track audio stays dry
    wet.setSize (2, n, false, false, true);
    wet.clear();
    synth.renderNextBlock (wet, midi, 0, n);
    hit = renderPlacements (wet, position ? &*position : nullptr) || hit;

    const juce::AudioBuffer<float>* result = &wet;

    if (apvts.getRawParameterValue ("space")->load() > 0.5f)
    {
        updateSpace (hit, position ? &*position : nullptr, n);
        const auto s = readSpaceSettings();
        spatialOut.setSize (2, n, false, false, true);
        wet.applyGain (0.6f);   // L and R become two sources; keep their sum at the dry level
        spatializer.process (wet.getReadPointer (0), wet.getReadPointer (1),
                             spatialOut.getWritePointer (0), spatialOut.getWritePointer (1), n,
                             getSpacePosition(), s.width, s.ambience, s.room);
        result = &spatialOut;
    }

    if (buffer.getNumChannels() >= 2)
    {
        buffer.addFrom (0, 0, *result, 0, 0, n);
        buffer.addFrom (1, 0, *result, 1, 0, n);
    }
    else
    {
        buffer.addFrom (0, 0, *result, 0, 0, n, 0.5f);
        buffer.addFrom (0, 0, *result, 1, 0, n, 0.5f);
    }

    applyOutputStage (buffer);
}

void VelthaProcessor::applyOutputStage (juce::AudioBuffer<float>& buffer)
{
    const int n = buffer.getNumSamples();
    buffer.applyGain (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    // Safety limiter: instant attack, ~150 ms release, ceiling -1 dBFS. It can never clip.
    const float ceiling = juce::Decibels::decibelsToGain (-1.0f);
    const float release = 1.0f - std::exp (-1.0f / (0.15f * (float) juce::jmax (1.0, getSampleRate())));
    const int chans = buffer.getNumChannels();
    float minGain = 1.0f, peakOut = 0.0f;

    for (int i = 0; i < n; ++i)
    {
        float peak = 0.0f;
        for (int c = 0; c < chans; ++c)
            peak = juce::jmax (peak, std::abs (buffer.getSample (c, i)));

        const float target = peak * limiterGain > ceiling ? ceiling / peak : 1.0f;
        limiterGain = target < limiterGain ? target : limiterGain + (target - limiterGain) * release;

        for (int c = 0; c < chans; ++c)
            buffer.setSample (c, i, buffer.getSample (c, i) * limiterGain);

        minGain = juce::jmin (minGain, limiterGain);
        peakOut = juce::jmax (peakOut, peak * limiterGain);
    }

    meterPeak.store (juce::jmax (peakOut, meterPeak.load() * 0.8f));
    if (minGain < 0.97f)
        limiting.store (true);
}

//==============================================================================
VelthaProcessor::SpaceSettings VelthaProcessor::readSpaceSettings() const
{
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    return { juce::roundToInt (get ("motion")), get ("azimuth"), get ("elevation"), get ("distance"),
             get ("width"), get ("speed"), get ("ambience"), juce::roundToInt (get ("room")) };
}

Spatializer::Position VelthaProcessor::randomScatter (float maxDistance)
{
    return { rng.nextFloat() * 360.0f - 180.0f, rng.nextFloat() * 75.0f - 15.0f,
             0.7f + rng.nextFloat() * juce::jmax (1.0f, maxDistance * 2.0f) };
}

Spatializer::Position VelthaProcessor::motionPosition (const SpaceSettings& s, double phase, double sinceHit,
                                                       Spatializer::Position scatter)
{
    switch (s.motion)
    {
        case orbitMotion:
            return { s.az + 360.0f * (float) (phase - std::floor (phase)), s.el, s.dist };

        case scatterMotion:
            return scatter;

        case riseMotion:
        {
            // spiral up and over your head after every hit
            const float t = (float) juce::jmin (sinceHit, 4.0);
            return { s.az + 360.0f * t, juce::jlimit (-40.0f, 88.0f, -40.0f + 128.0f * t), s.dist };
        }

        default:
            return { s.az, s.el, s.dist };
    }
}

void VelthaProcessor::updateSpace (bool hit, const juce::AudioPlayHead::PositionInfo* pos, int n)
{
    const auto s = readSpaceSettings();
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const double bpm = hostBpm.load() > 0.0 ? hostBpm.load() : 120.0;
    const double cycleQuarters = juce::jmax (0.25, (double) s.speedBars) * getBarLengthQuarters();
    const double cycleSamples = cycleQuarters * 60.0 / bpm * sr;

    if (hit)
    {
        lastHitSample = motionSamples;
        if (s.motion == scatterMotion)
            scatterPos = randomScatter (s.dist);
    }

    // lock the orbit to the song when the DAW is playing, otherwise free-run
    double phase = motionSamples / cycleSamples;
    if (pos != nullptr && pos->getIsPlaying())
        if (auto ppq = pos->getPpqPosition())
            phase = *ppq / cycleQuarters;

    auto p = motionPosition (s, phase, (motionSamples - lastHitSample) / cycleSamples, scatterPos);
    p.azimuth = std::fmod (p.azimuth + 540.0f, 360.0f) - 180.0f;
    curAz.store (p.azimuth);
    curEl.store (p.elevation);
    curDist.store (p.distance);

    motionSamples += n;
}


bool VelthaProcessor::renderPlacements (juce::AudioBuffer<float>& buffer, const juce::AudioPlayHead::PositionInfo* pos)
{
    const int n = buffer.getNumSamples();
    const double sr = getSampleRate();
    const bool playing = pos != nullptr && pos->getIsPlaying() && pos->getPpqPosition() && pos->getBpm() && sr > 0.0;

    if (! playing)
    {
        if (wasPlaying)
            for (auto& v : placementVoices) { v.active = false; v.data.reset(); }
        wasPlaying = false;
        return false;
    }
    bool triggered = false;
    wasPlaying = true;

    // trigger every placement whose position falls inside this block
    const double ppqStart = *pos->getPpqPosition();
    const double ppqPerSample = *pos->getBpm() / 60.0 / sr;
    const double ppqEnd = ppqStart + ppqPerSample * n;

    {
        const juce::SpinLock::ScopedTryLockType tl (placementLock);
        if (tl.isLocked())
        {
            for (auto& p : placements)
            {
                if (p.ppq < ppqStart) continue;
                if (p.ppq >= ppqEnd) break;
                if (p.data == nullptr) continue;

                auto* v = &placementVoices[0];
                for (auto& cand : placementVoices)
                    if (! cand.active) { v = &cand; break; }

                const int len = p.data->buffer.getNumSamples();
                const double ratio = std::pow (2.0, p.semis / 12.0) * p.data->sampleRate / sr;
                v->data = p.data;
                v->step = p.reverse ? -ratio : ratio;
                v->pos = p.reverse ? (double) len - 2.0 : 0.0;
                v->gain = p.gain;
                v->delay = juce::jlimit (0, n - 1, juce::roundToInt ((p.ppq - ppqStart) / ppqPerSample));
                v->active = true;
                triggered = true;
            }
        }
    }

    auto* outL = buffer.getWritePointer (0);
    auto* outR = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;

    for (auto& v : placementVoices)
    {
        if (! v.active || v.data == nullptr)
            continue;

        const auto& b = v.data->buffer;
        const int len = b.getNumSamples();
        const auto* inL = b.getReadPointer (0);
        const auto* inR = b.getReadPointer (b.getNumChannels() > 1 ? 1 : 0);

        for (int i = v.delay; i < n; ++i)
        {
            const int i0 = (int) v.pos;
            if (v.pos < 0.0 || i0 >= len - 1)
            {
                v.active = false;
                break;
            }
            const float frac = (float) (v.pos - i0);
            const float l = (inL[i0] + frac * (inL[i0 + 1] - inL[i0])) * v.gain;
            const float r = (inR[i0] + frac * (inR[i0 + 1] - inR[i0])) * v.gain;
            if (outR != nullptr) { outL[i] += l; outR[i] += r; }
            else                 { outL[i] += 0.5f * (l + r); }
            v.pos += v.step;
        }
        v.delay = 0;
    }
    return triggered;
}

//==============================================================================
double VelthaProcessor::placeAtPlayhead (double grid)
{
    auto s = getCurrentSample();
    double ppq = hostPpq.load();
    if (s == nullptr || ppq < -1.0e8)
        return -1.0;

    if (grid > 0.0)
        ppq = std::round (ppq / grid) * grid;

    Placement p;
    p.ppq = juce::jmax (0.0, ppq);
    p.data = s;
    p.semis = apvts.getRawParameterValue ("tune")->load() + apvts.getRawParameterValue ("fine")->load() / 100.0f;
    p.reverse = apvts.getRawParameterValue ("reverse")->load() > 0.5f;
    p.gain = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("gain")->load());

    {
        const juce::SpinLock::ScopedLockType sl (placementLock);
        auto it = std::upper_bound (placements.begin(), placements.end(), p.ppq,
                                    [] (double v, const Placement& x) { return v < x.ppq; });
        placements.insert (it, p);
    }
    lastPlaced = p.ppq;
    sendChangeMessage();
    return p.ppq;
}

void VelthaProcessor::undoLastPlacement()
{
    {
        const juce::SpinLock::ScopedLockType sl (placementLock);
        for (auto it = placements.begin(); it != placements.end(); ++it)
        {
            if (std::abs (it->ppq - lastPlaced) < 1.0e-9)
            {
                retiredPlacements.push_back (*it);
                placements.erase (it);
                break;
            }
        }
        lastPlaced = placements.empty() ? -1.0 : placements.back().ppq;
    }
    sendChangeMessage();
}

void VelthaProcessor::clearPlacements()
{
    {
        const juce::SpinLock::ScopedLockType sl (placementLock);
        for (auto& p : placements)
            retiredPlacements.push_back (p);
        placements.clear();
        lastPlaced = -1.0;
    }
    sendChangeMessage();
}

int VelthaProcessor::getNumPlacements() const
{
    const juce::SpinLock::ScopedLockType sl (const_cast<juce::SpinLock&> (placementLock));
    return (int) placements.size();
}

juce::String VelthaProcessor::describePosition (double ppq) const
{
    // bar.beat.sixteenth, counting from 1 like every DAW does
    const int num = juce::jmax (1, timeSigNum.load());
    const double beatLen = 4.0 / juce::jmax (1, timeSigDen.load());
    const double beats = ppq / beatLen;
    const int bar = (int) (beats / num);
    const double inBar = beats - bar * num;
    const int beat = (int) inBar;
    const int sixteenth = (int) ((inBar - beat) * 4.0 * beatLen);
    return juce::String (bar + 1) + "." + juce::String (beat + 1) + "." + juce::String (sixteenth + 1);
}

//==============================================================================
std::shared_ptr<SampleData> VelthaProcessor::readSample (const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr || reader->sampleRate <= 0)
        return nullptr;

    auto d = std::make_shared<SampleData>();
    const int n = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 90.0));
    const int ch = (int) juce::jlimit (1u, 2u, reader->numChannels);
    d->buffer.setSize (ch, n + 1);
    d->buffer.clear();
    reader->read (&d->buffer, 0, n, 0, true, ch > 1);
    d->sampleRate = reader->sampleRate;
    d->file = file;
    d->name = file.getFileNameWithoutExtension();

    // Even out levels: Mac sounds are often mastered right up to 0 dBFS, which clips as
    // soon as two overlap. Bring every sound to a -9 dBFS peak (boost at most +12 dB).
    float peak = 0.0f;
    for (int c = 0; c < ch; ++c)
        peak = juce::jmax (peak, d->buffer.getMagnitude (c, 0, n));
    if (peak > 1.0e-5f)
        d->buffer.applyGain (juce::jmin (4.0f, juce::Decibels::decibelsToGain (-9.0f) / peak));

    return d;
}

bool VelthaProcessor::loadSound (const juce::File& file, float knownMidi)
{
    auto d = readSample (file);
    if (d == nullptr)
        return false;

    const int n = d->buffer.getNumSamples() - 1;
    const int ch = d->buffer.getNumChannels();

    if (knownMidi >= 0.0f)
    {
        d->detectedMidi = knownMidi;
    }
    else
    {
        juce::AudioBuffer<float> mono (1, n);
        mono.copyFrom (0, 0, d->buffer, 0, 0, n);
        if (ch > 1)
        {
            mono.addFrom (0, 0, d->buffer, 1, 0, n);
            mono.applyGain (0.5f);
        }
        auto r = veltha::pitch::detect (mono.getReadPointer (0), n, d->sampleRate);
        d->detectedMidi = r.isPitched() ? veltha::pitch::hzToMidi (r.hz) : -1.0f;
    }

    std::shared_ptr<const SampleData> shared = d;
    {
        const juce::ScopedLock sl (sampleLock);
        if (current != nullptr)
            retired.push_back (current);
        current = shared;

        // free old samples no voice is using any more (message thread, not audio thread)
        retired.erase (std::remove_if (retired.begin(), retired.end(),
                                       [] (auto& s) { return s.use_count() == 1; }),
                       retired.end());
    }
    {
        const juce::SpinLock::ScopedLockType pl (placementLock);
        retiredPlacements.erase (std::remove_if (retiredPlacements.begin(), retiredPlacements.end(),
                                                 [] (auto& p) { return p.data.use_count() == 1; }),
                                 retiredPlacements.end());
    }

    rootMidi.store (d->detectedMidi >= 0.0f ? d->detectedMidi : 60.0f);

    synth.clearSounds();
    synth.addSound (new VelthaSound (shared));

    sendChangeMessage();
    return true;
}

std::shared_ptr<const SampleData> VelthaProcessor::getCurrentSample() const
{
    const juce::ScopedLock sl (sampleLock);
    return current;
}

void VelthaProcessor::preview()
{
    previewRequested.store (true);
}

void VelthaProcessor::setRootMidi (float m)
{
    rootMidi.store (juce::jlimit (0.0f, 127.0f, m));
    sendChangeMessage();
}

void VelthaProcessor::resetRootToDetected()
{
    if (auto s = getCurrentSample())
        setRootMidi (s->detectedMidi >= 0.0f ? s->detectedMidi : 60.0f);
}

//==============================================================================
juce::File VelthaProcessor::exportCurrent (bool tuneToGrid)
{
    auto s = getCurrentSample();
    if (s == nullptr)
        return {};

    const auto& host = getHostProfile();
    const double outRate = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;

    const float tune = apvts.getRawParameterValue ("tune")->load();
    const float fine = apvts.getRawParameterValue ("fine")->load();
    const bool rev   = apvts.getRawParameterValue ("reverse")->load() > 0.5f;
    const float gain = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("gain")->load());

    float semis = tune + fine / 100.0f;
    float pitchAfter = s->detectedMidi >= 0.0f ? s->detectedMidi + semis : -1.0f;

    if (tuneToGrid && pitchAfter >= 0.0f)
    {
        const float snapped = (float) juce::roundToInt (pitchAfter);
        semis += snapped - pitchAfter;
        pitchAfter = snapped;
    }

    // Resample (cubic) for pitch + sample-rate conversion in one pass.
    const double step = std::pow (2.0, semis / 12.0) * s->sampleRate / outRate;
    const int inLen = s->buffer.getNumSamples() - 1;
    const int outLen = juce::jmax (1, (int) ((double) inLen / step));
    const int ch = s->buffer.getNumChannels();

    juce::AudioBuffer<float> out (ch, outLen);
    for (int c = 0; c < ch; ++c)
    {
        const float* in = s->buffer.getReadPointer (c);
        float* o = out.getWritePointer (c);
        auto at = [&] (int i) { return in[juce::jlimit (0, inLen, i)]; };

        for (int i = 0; i < outLen; ++i)
        {
            const double p = i * step;
            const int i1 = (int) p;
            const float t = (float) (p - i1);
            const float y0 = at (i1 - 1), y1 = at (i1), y2 = at (i1 + 1), y3 = at (i1 + 2);
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            o[i] = gain * (((c3 * t + c2) * t + c1) * t + y1);
        }
    }
    if (rev)
        out.reverse (0, outLen);

    // Space on: export the binaural version, with room for the reverb tail
    const bool space = isSpaceOn();
    if (space)
    {
        const auto ss = readSpaceSettings();
        const int tail = (int) (outRate * (1.0 + 4.0 * ss.ambience / 100.0));
        const int total = outLen + tail;
        juce::AudioBuffer<float> dry (2, total), bin (2, total);
        dry.clear();
        dry.copyFrom (0, 0, out, 0, 0, outLen);
        dry.copyFrom (1, 0, out, ch > 1 ? 1 : 0, 0, outLen);

        Spatializer offline;
        const int block = 512;
        offline.prepare (outRate, block);

        const double bpm = getHostBpm() > 0.0 ? getHostBpm() : 120.0;
        const double cycleSamples = juce::jmax (0.25, (double) ss.speedBars) * getBarLengthQuarters() * 60.0 / bpm * outRate;
        juce::Random r;
        const Spatializer::Position scatter { r.nextFloat() * 360.0f - 180.0f, r.nextFloat() * 75.0f - 15.0f,
                                              0.7f + r.nextFloat() * juce::jmax (1.0f, ss.dist * 2.0f) };

        for (int i = 0; i < total; i += block)
        {
            const int n = juce::jmin (block, total - i);
            const double t = i / cycleSamples;
            offline.process (dry.getReadPointer (0, i), dry.getReadPointer (1, i),
                             bin.getWritePointer (0, i), bin.getWritePointer (1, i), n,
                             motionPosition (ss, t, t, scatter), ss.width, ss.ambience, ss.room);
        }
        out = std::move (bin);
    }

    // never write a clipped file
    float filePeak = 0.0f;
    for (int c = 0; c < out.getNumChannels(); ++c)
        filePeak = juce::jmax (filePeak, out.getMagnitude (c, 0, out.getNumSamples()));
    if (filePeak > 0.89f)
        out.applyGain (0.89f / filePeak);
    const int writeChannels = out.getNumChannels();
    const int writeLen = out.getNumSamples();

    auto name = s->name;
    if (pitchAfter >= 0.0f)
        name << " (" << (tuneToGrid ? host.noteName (pitchAfter) : host.noteNameWithCents (pitchAfter)) << ")";
    if (rev)
        name << " rev";
    if (space)
        name << " 3D";

    auto folder = host.exportFolder;
    folder.createDirectory();
    auto file = folder.getChildFile (juce::File::createLegalFileName (name) + "." + host.exportExtension);

    std::unique_ptr<juce::AudioFormat> fmt;
    if (host.exportExtension == "aif") fmt = std::make_unique<juce::AiffAudioFormat>();
    else                               fmt = std::make_unique<juce::WavAudioFormat>();

    file.deleteFile();
    auto stream = std::make_unique<juce::FileOutputStream> (file);
    if (! stream->openedOk())
        return {};

    std::unique_ptr<juce::AudioFormatWriter> writer (fmt->createWriterFor (stream.get(), outRate, (unsigned int) writeChannels,
                                                                           host.exportBitDepth, {}, 0));
    if (writer == nullptr)
        return {};
    stream.release(); // writer owns it now

    writer->writeFromAudioSampleBuffer (out, 0, writeLen);
    return file;
}

//==============================================================================
void VelthaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto s = getCurrentSample())
        state.setProperty ("soundPath", s->file.getFullPathName(), nullptr);
    state.setProperty ("rootMidi", (double) rootMidi.load(), nullptr);
    state.setProperty ("tuneToGrid", tuneExportsToGrid, nullptr);

    juce::ValueTree placed ("Placements");
    {
        const juce::SpinLock::ScopedLockType sl (placementLock);
        for (auto& p : placements)
        {
            juce::ValueTree t ("P");
            t.setProperty ("ppq", p.ppq, nullptr);
            t.setProperty ("path", p.data != nullptr ? p.data->file.getFullPathName() : juce::String(), nullptr);
            t.setProperty ("semis", (double) p.semis, nullptr);
            t.setProperty ("rev", p.reverse, nullptr);
            t.setProperty ("gain", (double) p.gain, nullptr);
            placed.appendChild (t, nullptr);
        }
    }
    state.removeChild (state.getChildWithName ("Placements"), nullptr);
    state.appendChild (placed, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void VelthaProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = juce::ValueTree::fromXml (*xml);
    apvts.replaceState (state);
    tuneExportsToGrid = (bool) state.getProperty ("tuneToGrid", true);

    std::vector<Placement> restored;
    std::map<juce::String, std::shared_ptr<const SampleData>> loaded;
    for (auto t : state.getChildWithName ("Placements"))
    {
        const auto path = t.getProperty ("path").toString();
        if (! loaded.count (path))
            loaded[path] = readSample (juce::File (path));
        if (loaded[path] == nullptr)
            continue;
        restored.push_back ({ (double) t.getProperty ("ppq"), loaded[path], (float) (double) t.getProperty ("semis"),
                              (bool) t.getProperty ("rev"), (float) (double) t.getProperty ("gain", 1.0) });
    }
    {
        const juce::SpinLock::ScopedLockType sl (placementLock);
        for (auto& p : placements)
            retiredPlacements.push_back (p);
        placements = std::move (restored);
    }

    const juce::File f (state.getProperty ("soundPath").toString());
    if (f.existsAsFile() && loadSound (f))
        setRootMidi ((float) (double) state.getProperty ("rootMidi", 60.0));
}

juce::AudioProcessorEditor* VelthaProcessor::createEditor()
{
    return new VelthaEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VelthaProcessor();
}
