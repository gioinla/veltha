#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_events/juce_events.h>
#include <juce_data_structures/juce_data_structures.h>
#include <map>

struct SoundEntry
{
    juce::File file;
    juce::String name;
    juce::String category;
    juce::int64 fileSize = 0;
    double lengthSeconds = 0.0;
    float detectedMidi = -1.0f;   // fractional MIDI note, < 0 = unpitched / unknown
    bool analysed = false;

    bool isPitched() const noexcept { return detectedMidi >= 0.0f; }
};

// Finds every sound on the Mac (and in folders you add), then works out each
// one's length and pitch in the background. Shared by all Veltha instances.
class SoundLibrary : public juce::ChangeBroadcaster,
                     private juce::Thread
{
public:
    SoundLibrary();
    ~SoundLibrary() override;

    struct Location { juce::String category; juce::File folder; bool recursive; };
    static juce::Array<Location> getBuiltInLocations();

    void rescan();
    void setDeepScan (bool shouldDeepScan);
    bool isDeepScan() const;

    std::vector<SoundEntry> snapshot() const;
    juce::String getStatus() const;
    bool isBusy() const { return isThreadRunning(); }

    juce::StringArray getUserFolders() const;
    void addUserFolder (const juce::File&);
    void removeUserFolder (const juce::File&);

    bool isFavourite (const juce::File&) const;
    void toggleFavourite (const juce::File&);

private:
    void run() override;
    void collect (std::vector<SoundEntry>&, bool deep);
    void analyseFrom (std::vector<SoundEntry>&, size_t first, juce::AudioFormatManager&);
    void addFolder (std::vector<SoundEntry>&, const juce::File& dir, const juce::String& category,
                    bool recursive, bool categoryFromSubfolder, juce::int64 maxBytes);
    void analyse (SoundEntry&, juce::AudioFormatManager&);
    void setStatus (const juce::String&);
    void saveCache();

    static juce::String deepCategoryFor (const juce::File&);

    mutable juce::CriticalSection lock;
    std::vector<SoundEntry> entries;
    juce::String status;

    juce::ApplicationProperties settings;
    std::unique_ptr<juce::XmlElement> cache;   // analysis cache: path + mod time -> length/pitch
    std::map<juce::String, juce::XmlElement*> cacheIndex;
};
