#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "HostProfile.h"
#include "SoundLibrary.h"
#include "Spatializer.h"
#include <array>
#include <map>

#ifndef VELTHA_FX
 #define VELTHA_FX 0
#endif

// The sample currently loaded into the sampler.
struct SampleData
{
    juce::AudioBuffer<float> buffer;
    double sampleRate = 44100.0;
    float detectedMidi = -1.0f;   // < 0 = unpitched
    juce::File file;
    juce::String name;
};

class VelthaProcessor : public juce::AudioProcessor,
                        public juce::ChangeBroadcaster
{
public:
    VelthaProcessor();
    ~VelthaProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Veltha"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    bool loadSound (const juce::File&, float knownMidi = -1.0f);
    void preview();
    std::shared_ptr<const SampleData> getCurrentSample() const;

    // Root = the MIDI note at which the sample plays at its original pitch.
    float getRootMidi() const { return rootMidi.load(); }
    void setRootMidi (float m);
    void resetRootToDetected();

    // Renders the current sound (with tune/reverse applied) to an audio file the
    // DAW can take, in the format the current host prefers.
    juce::File exportCurrent (bool tuneToGrid);

    const HostProfile& getHostProfile();
    double getHostBpm() const { return hostBpm.load(); }
    bool hostHasTimeline() const { return hostPpq.load() > -1.0e8; }

    //==============================================================================
    // "Print to track": drop the current sound at the host's playhead. Veltha plays
    // every placed sound in sync with the song, so freezing / bouncing this track
    // (each DAW names it differently, see HostProfile::printHowTo) turns them into
    // audio on the track Veltha lives on.
    struct Placement
    {
        double ppq = 0.0;                         // position in quarter notes
        std::shared_ptr<const SampleData> data;
        float semis = 0.0f;                       // transpose relative to the original
        bool reverse = false;
        float gain = 1.0f;
    };

    // grid in quarter notes (0 = no snapping). Returns the position used, or < 0 if no timeline.
    double placeAtPlayhead (double gridQuarterNotes);
    void undoLastPlacement();
    void clearPlacements();
    int getNumPlacements() const;
    juce::String describePosition (double ppq) const;
    double getBarLengthQuarters() const { return timeSigNum.load() * 4.0 / juce::jmax (1, timeSigDen.load()); }

    // Immersive / binaural "Space": where the sound currently is (for the radar display)
    enum Motion { fixedMotion, orbitMotion, scatterMotion, riseMotion };
    Spatializer::Position getSpacePosition() const { return { curAz.load(), curEl.load(), curDist.load() }; }
    bool isSpaceOn() const { return apvts.getRawParameterValue ("space")->load() > 0.5f; }
    bool isSpaceApple() const { return spaceUsesApple.load(); }

    // output meter: peak level after the limiter, and whether the limiter has been working
    float getMeterPeak() const { return meterPeak.load(); }
    bool takeLimitingFlag() { return limiting.exchange (false); }

    static constexpr bool isFxVariant()
    {
       #if VELTHA_FX
        return true;
       #else
        return false;
       #endif
    }

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboardState;
    juce::SharedResourcePointer<SoundLibrary> library;

    bool tuneExportsToGrid = true;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioFormatManager formats;
    juce::Synthesiser synth;

    mutable juce::CriticalSection sampleLock;
    std::shared_ptr<const SampleData> current;
    std::vector<std::shared_ptr<const SampleData>> retired;   // freed on the message thread

    std::atomic<float> rootMidi { 60.0f };
    std::atomic<bool> previewRequested { false };
    std::atomic<double> hostBpm { 0.0 };
    std::atomic<double> hostPpq { -1.0e9 };
    std::atomic<int> timeSigNum { 4 }, timeSigDen { 4 };

    std::shared_ptr<SampleData> readSample (const juce::File&);
    bool renderPlacements (juce::AudioBuffer<float>&, const juce::AudioPlayHead::PositionInfo*);
    void applyOutputStage (juce::AudioBuffer<float>&);
    float limiterGain = 1.0f;
    std::atomic<float> meterPeak { 0.0f };
    std::atomic<bool> limiting { false };

    struct SpaceSettings
    {
        int motion; float az, el, dist, width, speedBars, ambience; int room;
    };
    SpaceSettings readSpaceSettings() const;
    static Spatializer::Position motionPosition (const SpaceSettings&, double cyclePhase, double cyclesSinceHit,
                                                 Spatializer::Position scatter);
    Spatializer::Position randomScatter (float maxDistance);
    void updateSpace (bool hit, const juce::AudioPlayHead::PositionInfo*, int numSamples);

    Spatializer spatializer;
    juce::AudioBuffer<float> wet, spatialOut;
    double motionSamples = 0.0, lastHitSample = 0.0;
    Spatializer::Position scatterPos;
    juce::Random rng;
    std::atomic<float> curAz { 0.0f }, curEl { 0.0f }, curDist { 2.0f };
    std::atomic<bool> spaceUsesApple { false };

    juce::SpinLock placementLock;
    std::vector<Placement> placements;      // sorted by ppq
    std::vector<Placement> retiredPlacements;

    struct PlacementVoice
    {
        std::shared_ptr<const SampleData> data;
        double pos = 0.0, step = 1.0;
        float gain = 1.0f;
        int delay = 0;   // samples to wait inside the current block
        bool active = false;
    };
    std::array<PlacementVoice, 16> placementVoices;
    bool wasPlaying = false;
    double lastPlaced = -1.0;

    std::unique_ptr<HostProfile> hostProfile;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelthaProcessor)
};
