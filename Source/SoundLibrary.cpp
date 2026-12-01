#include "SoundLibrary.h"
#include "PitchDetector.h"
#include <set>

namespace
{
    const char* audioWildcard = "*.aif;*.aiff;*.aifc;*.caf;*.wav;*.m4r;*.m4a;*.mp3;*.flac";
    constexpr juce::int64 maxCuratedBytes = 40 * 1024 * 1024;
    constexpr juce::int64 maxDeepBytes    = 8 * 1024 * 1024;
}

SoundLibrary::SoundLibrary() : juce::Thread ("Veltha sound scan")
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Veltha";
    o.folderName = "Veltha";
    o.filenameSuffix = ".settings";
    o.osxLibrarySubFolder = "Application Support";
    settings.setStorageParameters (o);

    if (auto* props = settings.getUserSettings())
        cache = props->getXmlValue ("analysisCache");

    if (cache == nullptr)
        cache = std::make_unique<juce::XmlElement> ("Cache");

    rescan();
}

SoundLibrary::~SoundLibrary()
{
    stopThread (5000);
    saveCache();
}

juce::Array<SoundLibrary::Location> SoundLibrary::getBuiltInLocations()
{
    const auto home = juce::File::getSpecialLocation (juce::File::userHomeDirectory);
    const juce::String toneLib = "/System/Library/PrivateFrameworks/ToneLibrary.framework/Versions/A/Resources/";

    juce::Array<Location> l;
    l.add ({ "Alerts",      juce::File ("/System/Library/Sounds"), false });
    l.add ({ "System UI",   juce::File ("/System/Library/Components/CoreAudio.component/Contents/SharedSupport/SystemSounds"), true });
    l.add ({ "Alert Tones", juce::File (toneLib + "AlertTones"), true });
    l.add ({ "Ringtones",   juce::File (toneLib + "Ringtones"), true });
    l.add ({ "VoiceOver",   juce::File ("/System/Library/PrivateFrameworks/ScreenReader.framework/Versions/A/Resources/Sounds"), true });
    l.add ({ "Library",     juce::File ("/Library/Sounds"), true });
    l.add ({ "My Sounds",   home.getChildFile ("Library/Sounds"), true });
    return l;
}

void SoundLibrary::rescan()
{
    stopThread (5000);
    startThread (juce::Thread::Priority::low);
}

void SoundLibrary::setDeepScan (bool shouldDeepScan)
{
    if (auto* props = settings.getUserSettings())
        props->setValue ("deepScan", shouldDeepScan);
    rescan();
}

bool SoundLibrary::isDeepScan() const
{
    auto& s = const_cast<juce::ApplicationProperties&> (settings);
    if (auto* props = s.getUserSettings())
        return props->getBoolValue ("deepScan", false);
    return false;
}

std::vector<SoundEntry> SoundLibrary::snapshot() const
{
    const juce::ScopedLock sl (lock);
    return entries;
}

juce::String SoundLibrary::getStatus() const
{
    const juce::ScopedLock sl (lock);
    return status;
}

void SoundLibrary::setStatus (const juce::String& s)
{
    {
        const juce::ScopedLock sl (lock);
        status = s;
    }
    sendChangeMessage();
}

juce::StringArray SoundLibrary::getUserFolders() const
{
    const juce::ScopedLock sl (lock);
    auto& s = const_cast<juce::ApplicationProperties&> (settings);
    juce::StringArray a;
    if (auto* props = s.getUserSettings())
        a.addLines (props->getValue ("userFolders"));
    a.removeEmptyStrings();
    return a;
}

void SoundLibrary::addUserFolder (const juce::File& f)
{
    auto a = getUserFolders();
    a.addIfNotAlreadyThere (f.getFullPathName());
    {
        const juce::ScopedLock sl (lock);
        if (auto* props = settings.getUserSettings())
            props->setValue ("userFolders", a.joinIntoString ("\n"));
    }
    rescan();
}

void SoundLibrary::removeUserFolder (const juce::File& f)
{
    auto a = getUserFolders();
    a.removeString (f.getFullPathName());
    {
        const juce::ScopedLock sl (lock);
        if (auto* props = settings.getUserSettings())
            props->setValue ("userFolders", a.joinIntoString ("\n"));
    }
    rescan();
}

bool SoundLibrary::isFavourite (const juce::File& f) const
{
    const juce::ScopedLock sl (lock);
    auto& s = const_cast<juce::ApplicationProperties&> (settings);
    if (auto* props = s.getUserSettings())
        return juce::StringArray::fromLines (props->getValue ("favourites")).contains (f.getFullPathName());
    return false;
}

void SoundLibrary::toggleFavourite (const juce::File& f)
{
    {
        const juce::ScopedLock sl (lock);
        if (auto* props = settings.getUserSettings())
        {
            auto favs = juce::StringArray::fromLines (props->getValue ("favourites"));
            favs.removeEmptyStrings();
            if (favs.contains (f.getFullPathName()))
                favs.removeString (f.getFullPathName());
            else
                favs.add (f.getFullPathName());
            props->setValue ("favourites", favs.joinIntoString ("\n"));
            props->saveIfNeeded();
        }
    }
    sendChangeMessage();
}

//==============================================================================
void SoundLibrary::addFolder (std::vector<SoundEntry>& out, const juce::File& dir, const juce::String& category,
                              bool recursive, bool categoryFromSubfolder, juce::int64 maxBytes)
{
    if (! dir.isDirectory())
        return;

    for (const auto& item : juce::RangedDirectoryIterator (dir, recursive, audioWildcard,
                                                           juce::File::findFiles,
                                                           juce::File::FollowSymlinks::no))
    {
        if (threadShouldExit())
            return;

        const auto f = item.getFile();
        if (item.getFileSize() <= 0 || item.getFileSize() > maxBytes)
            continue;

        SoundEntry e;
        e.file = f;
        e.name = f.getFileNameWithoutExtension();
        e.fileSize = item.getFileSize();
        e.category = categoryFromSubfolder ? deepCategoryFor (f) : category;

        if (! categoryFromSubfolder && recursive)
        {
            const auto sub = f.getParentDirectory().getRelativePathFrom (dir);
            if (sub.isNotEmpty() && sub != ".")
                e.category << " / " << sub.replaceCharacter ('/', ' ');
        }

        out.push_back (std::move (e));
    }
}

juce::String SoundLibrary::deepCategoryFor (const juce::File& f)
{
    // Name a sound after the app / framework / bundle that ships it.
    for (auto p = f.getParentDirectory(); p.getFullPathName().length() > 1; p = p.getParentDirectory())
    {
        const auto ext = p.getFileExtension();
        if (ext == ".app" || ext == ".framework" || ext == ".bundle" || ext == ".component" || ext == ".appex")
            return "Deep / " + p.getFileNameWithoutExtension();
    }
    return "Deep / " + f.getParentDirectory().getFileName();
}

void SoundLibrary::collect (std::vector<SoundEntry>& out, bool deep)
{
    if (! deep)
    {
        for (auto& loc : getBuiltInLocations())
        {
            setStatus ("Scanning " + loc.category + "...");
            addFolder (out, loc.folder, loc.category, loc.recursive, false, maxCuratedBytes);
        }

        for (auto& path : getUserFolders())
        {
            juce::File dir (path);
            setStatus ("Scanning " + dir.getFileName() + "...");
            addFolder (out, dir, "Folder / " + dir.getFileName(), true, false, maxCuratedBytes);
        }
        return;
    }

    // Every short audio file Apple ships inside the OS and its apps.
    for (auto root : { "/System/Library", "/System/Applications", "/Applications" })
    {
        if (threadShouldExit())
            return;
        setStatus (juce::String ("Deep scanning ") + root + "...");
        std::vector<SoundEntry> found;
        addFolder (found, juce::File (root), {}, true, true, maxDeepBytes);

        for (auto& e : found)
        {
            const auto path = e.file.getFullPathName();
            if (path.contains ("/Apple Loops/") || path.contains ("/Caches/"))
                continue;
            out.push_back (std::move (e));
        }
    }
}

namespace
{
    // Drop exact duplicates (same path, or the same file copied in two places).
    void dedupe (std::vector<SoundEntry>& list, std::set<juce::String>& seen)
    {
        std::vector<SoundEntry> unique;
        unique.reserve (list.size());
        for (auto& e : list)
        {
            const auto key1 = e.file.getFullPathName();
            const auto key2 = e.file.getFileName().toLowerCase() + ":" + juce::String (e.fileSize);
            if (seen.count (key1) || seen.count (key2))
                continue;
            seen.insert (key1);
            seen.insert (key2);
            unique.push_back (std::move (e));
        }
        list = std::move (unique);
    }

    void sortEntries (std::vector<SoundEntry>& list)
    {
        std::sort (list.begin(), list.end(), [] (const SoundEntry& a, const SoundEntry& b)
        {
            if (a.category != b.category)
                return a.category.compareNatural (b.category) < 0;
            return a.name.compareNatural (b.name) < 0;
        });
    }
}

void SoundLibrary::analyse (SoundEntry& e, juce::AudioFormatManager& formats)
{
    const auto path = e.file.getFullPathName();
    const auto modTime = juce::String (e.file.getLastModificationTime().toMilliseconds());

    {
        const juce::ScopedLock sl (lock);
        auto it = cacheIndex.find (path);
        if (it != cacheIndex.end() && it->second->getStringAttribute ("t") == modTime)
        {
            e.lengthSeconds = it->second->getDoubleAttribute ("len");
            e.detectedMidi = (float) it->second->getDoubleAttribute ("midi", -1.0);
            e.analysed = true;
            return;
        }
    }

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (e.file));
    if (reader != nullptr && reader->sampleRate > 0)
    {
        e.lengthSeconds = (double) reader->lengthInSamples / reader->sampleRate;

        const int n = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 3.0));
        if (n > 0)
        {
            juce::AudioBuffer<float> buf ((int) juce::jlimit (1u, 2u, reader->numChannels), n);
            reader->read (&buf, 0, n, 0, true, buf.getNumChannels() > 1);
            if (buf.getNumChannels() > 1)
            {
                buf.addFrom (0, 0, buf, 1, 0, n);
                buf.applyGain (0, 0, n, 0.5f);
            }
            auto r = veltha::pitch::detect (buf.getReadPointer (0), n, reader->sampleRate);
            e.detectedMidi = r.isPitched() ? veltha::pitch::hzToMidi (r.hz) : -1.0f;
        }
    }
    e.analysed = true;

    const juce::ScopedLock sl (lock);
    auto it = cacheIndex.find (path);
    auto* c = it != cacheIndex.end() ? it->second : cache->createNewChildElement ("S");
    cacheIndex[path] = c;
    c->setAttribute ("p", path);
    c->setAttribute ("t", modTime);
    c->setAttribute ("len", e.lengthSeconds);
    c->setAttribute ("midi", (double) e.detectedMidi);
}

void SoundLibrary::saveCache()
{
    const juce::ScopedLock sl (lock);
    if (auto* props = settings.getUserSettings())
    {
        props->setValue ("analysisCache", cache.get());
        props->saveIfNeeded();
    }
}

void SoundLibrary::analyseFrom (std::vector<SoundEntry>& all, size_t first, juce::AudioFormatManager& formats)
{
    for (size_t i = first; i < all.size(); ++i)
    {
        if (threadShouldExit())
            return;

        analyse (all[i], formats);

        if (i % 16 == 15 || i + 1 == all.size())
        {
            {
                const juce::ScopedLock sl (lock);
                entries = all;
                status = juce::String ((int) all.size()) + " sounds  ·  analysed "
                         + juce::String ((int) i + 1) + "/" + juce::String ((int) all.size());
            }
            sendChangeMessage();
        }
    }
}

void SoundLibrary::run()
{
    {
        const juce::ScopedLock sl (lock);
        cacheIndex.clear();
        for (auto* c : cache->getChildIterator())
            cacheIndex[c->getStringAttribute ("p")] = c;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::set<juce::String> seen;

    // 1. the main Mac sounds + your folders: shown straight away
    std::vector<SoundEntry> all;
    collect (all, false);
    if (threadShouldExit())
        return;
    dedupe (all, seen);
    sortEntries (all);
    {
        const juce::ScopedLock sl (lock);
        entries = all;
    }
    setStatus (juce::String ((int) all.size()) + " sounds, analysing pitch...");
    analyseFrom (all, 0, formats);
    saveCache();

    // 2. deep scan: added to the list as it is found
    if (isDeepScan() && ! threadShouldExit())
    {
        std::vector<SoundEntry> deep;
        collect (deep, true);
        if (threadShouldExit())
            return;
        dedupe (deep, seen);
        sortEntries (deep);

        const size_t first = all.size();
        for (auto& e : deep)
            all.push_back (std::move (e));
        {
            const juce::ScopedLock sl (lock);
            entries = all;
        }
        setStatus (juce::String ((int) all.size()) + " sounds, analysing pitch...");
        analyseFrom (all, first, formats);
        saveCache();
    }

    if (! threadShouldExit())
        setStatus (juce::String ((int) all.size()) + " sounds");
}
