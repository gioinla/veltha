#include "Spatializer.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

#if defined (__APPLE__)
 #include <AudioToolbox/AudioToolbox.h>
#endif

namespace
{
    constexpr float pi = juce::MathConstants<float>::pi;

    float wrapDegrees (float a)
    {
        a = std::fmod (a + 180.0f, 360.0f);
        if (a < 0.0f) a += 360.0f;
        return a - 180.0f;
    }
}

//==============================================================================
// Simple binaural panner: interaural time + level differences, head shadow,
// a darker tone for sounds behind you, distance roll-off and a reverb.
struct Spatializer::Portable
{
    struct Ear
    {
        float delay = 0.0f, gain = 1.0f, coef = 0.0f, lp = 0.0f;
    };

    struct Source
    {
        std::vector<float> line;
        int write = 0;
        Ear ears[2];
    };

    void prepare (double sr, int)
    {
        sampleRate = sr;
        for (auto& s : sources)
        {
            s.line.assign ((size_t) (sr * 0.004) + 8, 0.0f);
            s.write = 0;
        }
        reverb.setSampleRate (sr);
        reverb.reset();
    }

    void targetsFor (float azDeg, float elDeg, float dist, Ear (&t)[2]) const
    {
        const float az = azDeg * pi / 180.0f;
        const float el = elDeg * pi / 180.0f;
        const float lateral = std::sin (az) * std::cos (el);           // -1 left .. +1 right
        const float latAngle = std::asin (juce::jlimit (-1.0f, 1.0f, lateral));
        const float itd = 0.0875f / 343.0f * (latAngle + std::sin (latAngle)); // Woodworth
        const float behind = std::cos (az) < 0.0f ? -std::cos (az) : 0.0f;
        const float distGain = 1.0f / juce::jmax (0.6f, dist);

        for (int ear = 0; ear < 2; ++ear)
        {
            const float side = ear == 0 ? -lateral : lateral;          // >0 = this ear faces the sound
            const float far = juce::jmax (0.0f, -side);
            const float cutoff = juce::jlimit (800.0f, 20000.0f,
                                               (18000.0f - 14000.0f * far) * (1.0f - 0.45f * behind));
            t[ear].coef = std::exp (-2.0f * pi * cutoff / (float) sampleRate);
            t[ear].gain = distGain * (1.0f - 0.45f * far) * (1.0f + 0.15f * juce::jmax (0.0f, side));
            t[ear].delay = (ear == 0 ? juce::jmax (0.0f, itd) : juce::jmax (0.0f, -itd)) * (float) sampleRate;
        }
    }

    void process (const float* const* in, float* outL, float* outR, int n,
                  const Position (&pos)[2], float ambience, int room)
    {
        juce::FloatVectorOperations::clear (outL, n);
        juce::FloatVectorOperations::clear (outR, n);
        float* outs[2] = { outL, outR };

        for (int si = 0; si < 2; ++si)
        {
            auto& s = sources[si];
            Ear target[2];
            targetsFor (pos[si].azimuth, pos[si].elevation, pos[si].distance, target);
            const int len = (int) s.line.size();

            for (int ear = 0; ear < 2; ++ear)
            {
                auto& e = s.ears[ear];
                const float dDelay = (target[ear].delay - e.delay) / (float) n;
                const float dGain  = (target[ear].gain - e.gain) / (float) n;
                const float dCoef  = (target[ear].coef - e.coef) / (float) n;
                int w = s.write;
                float delay = e.delay, gain = e.gain, coef = e.coef, lp = e.lp;

                for (int i = 0; i < n; ++i)
                {
                    if (ear == 0)
                        s.line[(size_t) ((w + i) % len)] = in[si][i];

                    const float readPos = (float) (w + i) - delay;
                    const float rp = readPos < 0.0f ? readPos + (float) len : readPos;
                    const int i0 = (int) rp % len;
                    const int i1 = (i0 + 1) % len;
                    const float fr = rp - std::floor (rp);
                    const float x = s.line[(size_t) i0] + fr * (s.line[(size_t) i1] - s.line[(size_t) i0]);

                    lp = x + coef * (lp - x);
                    outs[ear][i] += lp * gain * 0.7071f;

                    delay += dDelay; gain += dGain; coef += dCoef;
                }
                e = target[ear];
                e.lp = lp;
            }
            s.write = (s.write + n) % len;
        }

        static const float sizes[] = { 0.25f, 0.4f, 0.55f, 0.7f, 0.82f, 0.6f, 0.95f };
        juce::Reverb::Parameters p;
        p.roomSize = sizes[juce::jlimit (0, 6, room)];
        p.damping = room == plate ? 0.2f : 0.45f;
        p.dryLevel = 0.5f;   // = unity gain inside juce::Reverb
        p.wetLevel = juce::jlimit (0.0f, 1.0f, ambience / 100.0f) * (0.25f + 0.02f * pos[0].distance);
        p.width = 1.0f;
        reverb.setParameters (p);
        reverb.processStereo (outL, outR, n);
    }

    double sampleRate = 44100.0;
    Source sources[2];
    juce::Reverb reverb;
};

//==============================================================================
#if defined (__APPLE__)
// Apple's spatial renderer (the engine behind Spatial Audio), hosted directly.
struct Spatializer::Apple
{
    ~Apple()
    {
        if (unit != nullptr)
        {
            AudioUnitUninitialize (unit);
            AudioComponentInstanceDispose (unit);
        }
        std::free (abl);
    }

    static OSStatus feed (void* ref, AudioUnitRenderActionFlags*, const AudioTimeStamp*,
                          UInt32 bus, UInt32 frames, AudioBufferList* io)
    {
        auto* self = static_cast<Apple*> (ref);
        const float* src = bus < 2 ? self->src[bus] : nullptr;
        for (UInt32 b = 0; b < io->mNumberBuffers; ++b)
        {
            auto* dst = static_cast<float*> (io->mBuffers[b].mData);
            if (dst == nullptr) continue;
            if (src != nullptr) std::memcpy (dst, src + self->offset, frames * sizeof (float));
            else                std::memset (dst, 0, frames * sizeof (float));
        }
        return noErr;
    }

    bool create (double sampleRate, int maxBlock)
    {
        blockSize = juce::jmax (64, maxBlock);

        AudioComponentDescription desc {};
        desc.componentType = kAudioUnitType_Mixer;
        desc.componentSubType = kAudioUnitSubType_SpatialMixer;
        desc.componentManufacturer = kAudioUnitManufacturer_Apple;

        auto comp = AudioComponentFindNext (nullptr, &desc);
        if (comp == nullptr || AudioComponentInstanceNew (comp, &unit) != noErr)
            return false;

        UInt32 buses = 2;
        AudioUnitSetProperty (unit, kAudioUnitProperty_ElementCount, kAudioUnitScope_Input, 0, &buses, sizeof (buses));
        UInt32 maxFrames = (UInt32) blockSize;
        AudioUnitSetProperty (unit, kAudioUnitProperty_MaximumFramesPerSlice, kAudioUnitScope_Global, 0, &maxFrames, sizeof (maxFrames));

        auto format = [sampleRate] (UInt32 channels)
        {
            AudioStreamBasicDescription f {};
            f.mSampleRate = sampleRate;
            f.mFormatID = kAudioFormatLinearPCM;
            f.mFormatFlags = kAudioFormatFlagsNativeFloatPacked | kAudioFormatFlagIsNonInterleaved;
            f.mBytesPerPacket = 4; f.mFramesPerPacket = 1; f.mBytesPerFrame = 4;
            f.mChannelsPerFrame = channels; f.mBitsPerChannel = 32;
            return f;
        };

        const auto mono = format (1), stereo = format (2);

        for (UInt32 bus = 0; bus < 2; ++bus)
        {
            if (AudioUnitSetProperty (unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, bus, &mono, sizeof (mono)) != noErr)
                return false;

            UInt32 algo = kSpatializationAlgorithm_HRTFHQ;
            AudioUnitSetProperty (unit, kAudioUnitProperty_SpatializationAlgorithm, kAudioUnitScope_Input, bus, &algo, sizeof (algo));

            if (__builtin_available (macOS 12.0, *))
            {
                UInt32 mode = kSpatialMixerSourceMode_PointSource;
                AudioUnitSetProperty (unit, kAudioUnitProperty_SpatialMixerSourceMode, kAudioUnitScope_Input, bus, &mode, sizeof (mode));
            }

            MixerDistanceParams dp { 1.0f, 30.0f, 18.0f };
            AudioUnitSetProperty (unit, kAudioUnitProperty_3DMixerDistanceParams, kAudioUnitScope_Input, bus, &dp, sizeof (dp));

            AURenderCallbackStruct cb { &Apple::feed, this };
            if (AudioUnitSetProperty (unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, bus, &cb, sizeof (cb)) != noErr)
                return false;
        }

        if (AudioUnitSetProperty (unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output, 0, &stereo, sizeof (stereo)) != noErr)
            return false;

        if (__builtin_available (macOS 12.3, *))
        {
            UInt32 out = kSpatialMixerOutputType_Headphones;   // binaural
            AudioUnitSetProperty (unit, kAudioUnitProperty_SpatialMixerOutputType, kAudioUnitScope_Global, 0, &out, sizeof (out));
        }

        if (__builtin_available (macOS 14.0, *))
        {
            UInt32 personal = kSpatialMixerPersonalizedHRTFMode_Auto;  // uses the listener's personalised profile if set up
            AudioUnitSetProperty (unit, kAudioUnitProperty_SpatialMixerPersonalizedHRTFMode, kAudioUnitScope_Global, 0, &personal, sizeof (personal));
        }

        UInt32 useReverb = 1;
        AudioUnitSetProperty (unit, kAudioUnitProperty_UsesInternalReverb, kAudioUnitScope_Global, 0, &useReverb, sizeof (useReverb));

        if (AudioUnitInitialize (unit) != noErr)
            return false;

        abl = static_cast<AudioBufferList*> (std::calloc (1, offsetof (AudioBufferList, mBuffers) + 2 * sizeof (AudioBuffer)));
        abl->mNumberBuffers = 2;
        return true;
    }

    void setRoom (int room)
    {
        if (room == lastRoom) return;
        lastRoom = room;
        static const UInt32 rooms[] = { kReverbRoomType_SmallRoom, kReverbRoomType_MediumRoom, kReverbRoomType_LargeRoom,
                                        kReverbRoomType_MediumHall, kReverbRoomType_LargeHall, kReverbRoomType_Plate,
                                        kReverbRoomType_Cathedral };
        UInt32 r = rooms[juce::jlimit (0, 6, room)];
        AudioUnitSetProperty (unit, kAudioUnitProperty_ReverbRoomType, kAudioUnitScope_Global, 0, &r, sizeof (r));
    }

    bool process (const float* inL, const float* inR, float* outL, float* outR, int n,
                  const Position (&pos)[2], float ambience, int room)
    {
        setRoom (room);
        for (UInt32 bus = 0; bus < 2; ++bus)
        {
            AudioUnitSetParameter (unit, kSpatialMixerParam_Azimuth,     kAudioUnitScope_Input, bus, pos[bus].azimuth, 0);
            AudioUnitSetParameter (unit, kSpatialMixerParam_Elevation,   kAudioUnitScope_Input, bus, pos[bus].elevation, 0);
            AudioUnitSetParameter (unit, kSpatialMixerParam_Distance,    kAudioUnitScope_Input, bus, pos[bus].distance, 0);
            AudioUnitSetParameter (unit, kSpatialMixerParam_ReverbBlend, kAudioUnitScope_Input, bus, juce::jlimit (0.0f, 100.0f, ambience), 0);
        }

        src[0] = inL;
        src[1] = inR;
        for (int done = 0; done < n;)
        {
            const int chunk = juce::jmin (blockSize, n - done);
            offset = done;
            abl->mBuffers[0] = { 1, (UInt32) (chunk * sizeof (float)), outL + done };
            abl->mBuffers[1] = { 1, (UInt32) (chunk * sizeof (float)), outR + done };

            AudioTimeStamp ts {};
            ts.mSampleTime = sampleTime;
            ts.mFlags = kAudioTimeStampSampleTimeValid;
            AudioUnitRenderActionFlags flags = 0;

            if (AudioUnitRender (unit, &flags, &ts, 0, (UInt32) chunk, abl) != noErr)
                return false;

            sampleTime += chunk;
            done += chunk;
        }
        return true;
    }

    AudioUnit unit = nullptr;
    AudioBufferList* abl = nullptr;
    const float* src[2] = {};
    int offset = 0, blockSize = 512, lastRoom = -1;
    Float64 sampleTime = 0;
};
#else
struct Spatializer::Apple {};
#endif

//==============================================================================
Spatializer::Spatializer() : portable (std::make_unique<Portable>()) {}
Spatializer::~Spatializer() = default;

void Spatializer::prepare (double sampleRate, int maxBlockSize)
{
    portable->prepare (sampleRate, maxBlockSize);
   #if defined (__APPLE__)
    apple = std::make_unique<Apple>();
    if (! apple->create (sampleRate, maxBlockSize))
        apple.reset();
   #endif
}

bool Spatializer::isUsingApple() const { return apple != nullptr; }

void Spatializer::process (const float* inL, const float* inR, float* outL, float* outR, int n,
                           Position centre, float width, float ambience, int room)
{
    const Position pos[2] = {
        { wrapDegrees (centre.azimuth - width * 0.5f), centre.elevation, centre.distance },
        { wrapDegrees (centre.azimuth + width * 0.5f), centre.elevation, centre.distance },
    };

   #if defined (__APPLE__)
    if (apple != nullptr && apple->process (inL, inR, outL, outR, n, pos, ambience, room))
        return;
    apple.reset();   // Apple renderer failed: fall back for good
   #endif

    const float* in[2] = { inL, inR };
    portable->process (in, outL, outR, n, pos, ambience, room);
}
