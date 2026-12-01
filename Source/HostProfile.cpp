#include "HostProfile.h"

juce::String HostProfile::noteName (float midi) const
{
    return juce::MidiMessage::getMidiNoteName (juce::roundToInt (midi), true, true, middleCOctave);
}

juce::String HostProfile::noteNameWithCents (float midi) const
{
    const int nearest = juce::roundToInt (midi);
    const int cents = juce::roundToInt ((midi - (float) nearest) * 100.0f);
    auto s = noteName (midi);
    if (cents != 0)
        s << (cents > 0 ? " +" : " ") << cents << "c";
    return s;
}

HostProfile HostProfile::detect (juce::AudioProcessor::WrapperType wrapper)
{
    HostProfile p;
    const auto music = juce::File::getSpecialLocation (juce::File::userMusicDirectory);
    const auto generic = music.getChildFile ("Veltha Sounds");

    p.exportExtension = "wav";
    p.exportFolder = generic;

    if (wrapper == juce::AudioProcessor::wrapperType_Standalone)
    {
        p.kind = Kind::Standalone;
        p.name = "Standalone";
        p.middleCOctave = 4;
        p.tips = { "Drag any sound out of the list onto your desktop, Finder or any DAW.",
                   "Arrow keys browse, Space previews, R picks a random sound.",
                   "Play it with the on-screen keys or any MIDI keyboard (Options > Audio/MIDI Settings)." };
        return p;
    }

    juce::PluginHostType host;

    if (host.isAbletonLive())
    {
        p.kind = Kind::Ableton;
        p.name = "Ableton Live";
        p.middleCOctave = 3;
        // Live indexes its User Library, so exported sounds show up in Live's browser too.
        auto userLib = music.getChildFile ("Ableton/User Library");
        p.exportFolder = userLib.isDirectory() ? userLib.getChildFile ("Samples/Veltha") : generic;
        p.tips = { "Drag a sound from the list straight onto an audio track, a Simpler, or a Drum Rack pad.",
                   "Exports land in your User Library > Samples > Veltha, so they appear in Live's browser.",
                   "Key-track off = every key plays the sound at its own pitch (drum-pad style)." };
        p.printHowTo = "To make placed sounds real audio on this track: right-click the track title > Freeze Track, then Flatten.";
    }
    else if (host.isLogic() || host.isGarageBand())
    {
        const bool gb = host.isGarageBand();
        p.kind = gb ? Kind::GarageBand : Kind::Logic;
        p.name = gb ? "GarageBand" : "Logic Pro";
        p.middleCOctave = 3;
        p.exportExtension = "aif";
        p.tips = { "Drag a sound from the list onto an audio track or into the tracks area to make a new region.",
                   "Drop it on Quick Sampler / Sampler for deeper editing; Veltha already tells you its root note.",
                   "Exports are AIFF, Logic's native format." };
        p.printHowTo = gb ? "To make placed sounds audio: Share > Export, or record this track's output onto an audio track."
                          : "To make placed sounds audio on this track: select it and use Track > Bounce in Place (Ctrl-B), choose Replace.";
    }
    else if (host.isProTools())
    {
        p.kind = Kind::ProTools;
        p.name = "Pro Tools";
        p.tips = { "Drag a sound onto a track or the Clip List; exports match your session sample rate." };
        p.printHowTo = "To make placed sounds audio on this track: Track > Commit (or Freeze).";
    }
    else if (host.isFruityLoops())
    {
        p.kind = Kind::FLStudio;
        p.name = "FL Studio";
        p.middleCOctave = 5;
        p.tips = { "Drag a sound into the Playlist or onto the Channel Rack.",
                   "FL names middle C as C5 — Veltha's note names follow that." };
        p.printHowTo = "To make placed sounds audio: route this channel to a mixer track and use Render to audio / Consolidate.";
    }
    else if (host.isReaper())
    {
        p.kind = Kind::Reaper;
        p.name = "REAPER";
        p.middleCOctave = 4;
        p.tips = { "Drag a sound onto any track to create an item at the mouse position." };
        p.printHowTo = "To make placed sounds audio on this track: Track > Freeze tracks > Freeze to stereo.";
    }
    else if (host.isBitwigStudio())
    {
        p.kind = Kind::Bitwig;
        p.name = "Bitwig Studio";
        p.tips = { "Drag a sound onto an audio track, a clip slot, or a Sampler device." };
        p.printHowTo = "To make placed sounds audio on this track: right-click the clip > Bounce in Place, or Freeze the track.";
    }
    else if (host.isCubase() || host.isNuendo())
    {
        p.kind = Kind::Cubase;
        p.name = host.isNuendo() ? "Nuendo" : "Cubase";
        p.tips = { "Drag a sound into the project window to create an audio event." };
        p.printHowTo = "To make placed sounds audio: select the part/range and use Edit > Render in Place.";
    }
    else if (host.isStudioOne())
    {
        p.kind = Kind::StudioOne;
        p.name = "Studio One";
        p.tips = { "Drag a sound onto a track, or onto SampleOne / Impact pads." };
        p.printHowTo = "To make placed sounds audio on this track: right-click the track > Transform to Audio Track.";
    }
    else
    {
        p.kind = Kind::Other;
        p.name = host.getHostDescription();
        p.tips = { "Drag a sound from the list into your host's timeline or sampler." };
        p.printHowTo = "To make placed sounds audio: freeze, bounce or render this track in your host.";
    }

    return p;
}
