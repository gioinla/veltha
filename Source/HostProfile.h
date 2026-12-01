#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Everything Veltha changes depending on where it is running.
struct HostProfile
{
    enum class Kind { Standalone, Ableton, Logic, GarageBand, ProTools, FLStudio,
                      Reaper, Bitwig, Cubase, StudioOne, Other };

    Kind kind = Kind::Other;
    juce::String name;               // "Ableton Live", "Logic Pro", ...
    juce::String exportExtension;    // "wav" or "aif"
    int exportBitDepth = 24;
    int middleCOctave = 3;           // how this DAW names MIDI note 60 (C3, C4, C5)
    juce::File exportFolder;         // where dragged/exported sounds land
    juce::StringArray tips;          // host-specific "how to use me here"
    juce::String printHowTo;         // how to turn placed sounds into audio on this track

    juce::String noteName (float midi) const;          // "C#4"
    juce::String noteNameWithCents (float midi) const; // "C#4 +12c"

    static HostProfile detect (juce::AudioProcessor::WrapperType wrapper);
};
