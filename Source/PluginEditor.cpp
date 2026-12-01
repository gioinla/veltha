#include "PluginEditor.h"
#include <tuple>

namespace colours
{
    const juce::Colour bg       { 0xff121418 };
    const juce::Colour panel    { 0xff1b1e24 };
    const juce::Colour row      { 0xff22262e };
    const juce::Colour text     { 0xffe6e8ec };
    const juce::Colour dim      { 0xff8a919e };
    const juce::Colour accent   { 0xff5ad1b3 };
    const juce::Colour accent2  { 0xffffb454 };
}

//==============================================================================
struct VelthaEditor::CategoryModel : public juce::ListBoxModel
{
    explicit CategoryModel (VelthaEditor& e) : ed (e) {}
    int getNumRows() override { return ed.categories.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, ed.categories.size()))
            return;
        if (selected)
            g.fillAll (colours::row);
        g.setColour (selected ? colours::accent : colours::text);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (ed.categories[row], 10, 0, w - 14, h, juce::Justification::centredLeft, true);
    }

    void selectedRowsChanged (int row) override
    {
        if (juce::isPositiveAndBelow (row, ed.categories.size()))
        {
            ed.category = ed.categories[row].upToFirstOccurrenceOf ("  (", false, false);
            ed.refreshFilter();
        }
    }

    VelthaEditor& ed;
};

//==============================================================================
struct VelthaEditor::SoundModel : public juce::ListBoxModel
{
    explicit SoundModel (VelthaEditor& e) : ed (e) {}
    int getNumRows() override { return (int) ed.visible.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected) override
    {
        if (! juce::isPositiveAndBelow (row, (int) ed.visible.size()))
            return;

        const auto& e = ed.entries[(size_t) ed.visible[(size_t) row]];
        const auto& host = ed.proc.getHostProfile();

        g.fillAll (selected ? colours::row.brighter (0.15f) : (row % 2 ? colours::panel : colours::panel.brighter (0.03f)));
        if (selected)
        {
            g.setColour (colours::accent);
            g.fillRect (0, 0, 3, h);
        }

        const bool fav = ed.library.isFavourite (e.file);
        g.setFont (juce::FontOptions (14.0f));
        g.setColour (fav ? colours::accent2 : colours::dim.withAlpha (0.4f));
        g.drawText (fav ? juce::String::fromUTF8 ("\xe2\x98\x85") : juce::String::fromUTF8 ("\xe2\x98\x86"),
                    8, 0, 18, h, juce::Justification::centred);

        const int noteW = 80, lenW = 56, catW = juce::jmin (220, w / 3);
        const int nameW = w - 32 - noteW - lenW - catW - 10;

        g.setColour (colours::text);
        g.drawText (e.name, 32, 0, nameW, h, juce::Justification::centredLeft, true);

        g.setFont (juce::FontOptions (12.0f));
        g.setColour (colours::dim);
        g.drawText (e.category, 32 + nameW, 0, catW, h, juce::Justification::centredLeft, true);

        juce::String note = ! e.analysed ? "..." : e.isPitched() ? host.noteNameWithCents (e.detectedMidi) : "perc";
        g.setColour (e.isPitched() ? colours::accent : colours::dim);
        g.drawText (note, 32 + nameW + catW, 0, noteW, h, juce::Justification::centredLeft, true);

        g.setColour (colours::dim);
        g.drawText (e.analysed ? juce::String (e.lengthSeconds, 2) + "s" : "",
                    w - lenW - 6, 0, lenW, h, juce::Justification::centredRight, true);
    }

    void selectedRowsChanged (int row) override
    {
        if (juce::isPositiveAndBelow (row, (int) ed.visible.size()) && ! ed.suppressSelection)
            ed.loadEntry (ed.entries[(size_t) ed.visible[(size_t) row]], ed.autoAudition.getToggleState());
    }

    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { ed.proc.preview(); }
    void returnKeyPressed (int) override { ed.proc.preview(); }

    juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override
    {
        return rows.size() > 0 ? juce::var ("veltha-sound") : juce::var();
    }

    VelthaEditor& ed;
};

//==============================================================================
class VelthaEditor::Waveform : public juce::Component
{
public:
    explicit Waveform (VelthaProcessor& p) : proc (p) {}

    void setSample (std::shared_ptr<const SampleData> s)
    {
        sample = std::move (s);
        peaks.clear();
        if (sample != nullptr && sample->buffer.getNumSamples() > 0)
        {
            const int buckets = 400;
            const auto& b = sample->buffer;
            const int per = juce::jmax (1, b.getNumSamples() / buckets);
            for (int i = 0; i < b.getNumSamples(); i += per)
            {
                float m = 0.0f;
                for (int c = 0; c < b.getNumChannels(); ++c)
                    m = juce::jmax (m, b.getMagnitude (c, i, juce::jmin (per, b.getNumSamples() - i)));
                peaks.push_back (m);
            }
        }
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::bg);
        g.fillRoundedRectangle (r, 6.0f);

        if (peaks.empty())
        {
            g.setColour (colours::dim);
            g.setFont (juce::FontOptions (13.0f));
            g.drawText ("Pick a sound", r, juce::Justification::centred);
            return;
        }

        float maxPeak = 0.0001f;
        for (auto p : peaks) maxPeak = juce::jmax (maxPeak, p);

        const float mid = r.getCentreY();
        const float bw = r.getWidth() / (float) peaks.size();
        g.setColour (colours::accent.withAlpha (0.85f));
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const float hgt = juce::jmax (1.0f, (peaks[i] / maxPeak) * (r.getHeight() * 0.45f));
            g.fillRect (r.getX() + (float) i * bw, mid - hgt, juce::jmax (1.0f, bw - 0.5f), hgt * 2.0f);
        }

        g.setColour (colours::dim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("click to play  ·  drag into your DAW", r.reduced (8, 4), juce::Justification::bottomRight);
    }

    void mouseDown (const juce::MouseEvent&) override { proc.preview(); }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getDistanceFromDragStart() > 6)
            if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
                if (! c->isDragAndDropActive())
                    c->startDragging ("veltha-sound", this);
    }

private:
    VelthaProcessor& proc;
    std::shared_ptr<const SampleData> sample;
    std::vector<float> peaks;
};


//==============================================================================
// Top-down view: you are in the middle facing up. The dot is the sound;
// it grows and brightens as it rises above you.
class VelthaEditor::Radar : public juce::Component
{
public:
    explicit Radar (VelthaProcessor& p) : proc (p) {}

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        const float size = juce::jmin (r.getWidth(), r.getHeight());
        r = r.withSizeKeepingCentre (size, size);
        const auto c = r.getCentre();
        const float rad = size * 0.5f;
        const bool on = proc.isSpaceOn();

        g.setColour (colours::bg);
        g.fillEllipse (r);
        g.setColour (colours::dim.withAlpha (0.35f));
        for (float k : { 1.0f, 0.66f, 0.33f })
            g.drawEllipse (r.withSizeKeepingCentre (size * k, size * k), 1.0f);
        g.drawLine (c.x, r.getY(), c.x, r.getBottom(), 0.5f);
        g.drawLine (r.getX(), c.y, r.getRight(), c.y, 0.5f);

        // the listener (nose points forward)
        g.setColour (colours::text.withAlpha (0.8f));
        g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
        g.drawLine (c.x, c.y - 5.0f, c.x, c.y - 9.0f, 2.0f);

        if (! on)
        {
            g.setColour (colours::dim);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText ("off", r.removeFromBottom (14.0f), juce::Justification::centred);
            return;
        }

        const auto p = proc.getSpacePosition();
        const float az = juce::degreesToRadians (p.azimuth);
        const float elFactor = std::cos (juce::degreesToRadians (p.elevation));
        const float d = juce::jlimit (0.15f, 1.0f, std::sqrt (p.distance / 15.0f)) * elFactor;
        const juce::Point<float> dot (c.x + std::sin (az) * d * (rad - 6.0f), c.y - std::cos (az) * d * (rad - 6.0f));

        const float lift = juce::jlimit (0.0f, 1.0f, (p.elevation + 45.0f) / 135.0f);
        const float dotSize = 6.0f + 8.0f * lift;
        g.setColour (colours::accent.withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (dotSize * 2.2f, dotSize * 2.2f).withCentre (dot));
        g.setColour (colours::accent.interpolatedWith (juce::Colours::white, lift * 0.6f));
        g.fillEllipse (juce::Rectangle<float> (dotSize, dotSize).withCentre (dot));

        g.setColour (colours::dim);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (proc.isSpaceApple() ? "Apple binaural" : "binaural", getLocalBounds().removeFromBottom (12),
                    juce::Justification::centred);
    }

private:
    VelthaProcessor& proc;
};


//==============================================================================
// Output level after the limiter. Turns orange when the limiter is catching peaks.
class VelthaEditor::Meter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Meter (VelthaProcessor& p) : proc (p) {}

    void update()
    {
        level = juce::jmax (proc.getMeterPeak(), level * 0.85f);
        if (proc.takeLimitingFlag())
            holdFrames = 20;
        else if (holdFrames > 0)
            --holdFrames;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour (colours::bg);
        g.fillRoundedRectangle (r, 2.0f);
        const float db = juce::Decibels::gainToDecibels (level, -60.0f);
        const float frac = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (holdFrames > 0 ? colours::accent2 : colours::accent);
        g.fillRoundedRectangle (r.withTrimmedTop (r.getHeight() * (1.0f - frac)), 2.0f);
    }

private:
    VelthaProcessor& proc;
    float level = 0.0f;
    int holdFrames = 0;
};

//==============================================================================
namespace
{
    void styleLabel (juce::Label& l, float size, juce::Colour c, juce::Justification j = juce::Justification::centredLeft)
    {
        l.setFont (juce::FontOptions (size));
        l.setColour (juce::Label::textColourId, c);
        l.setJustificationType (j);
    }

    void styleKnob (juce::Slider& s, juce::Label& l, const juce::String& name, juce::Component& parent)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 16);
        s.setColour (juce::Slider::rotarySliderFillColourId, colours::accent);
        s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        l.setText (name, juce::dontSendNotification);
        styleLabel (l, 12.0f, colours::dim, juce::Justification::centred);
        parent.addAndMakeVisible (s);
        parent.addAndMakeVisible (l);
    }

    const char* noteNames[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
}

VelthaEditor::VelthaEditor (VelthaProcessor& p)
    : AudioProcessorEditor (p), proc (p), library (*p.library),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    laf.setColourScheme ({ colours::bg, colours::panel, colours::panel, colours::dim, colours::text,
                           colours::accent, juce::Colours::black, colours::accent, colours::text });
    setLookAndFeel (&laf);

    const auto& host = proc.getHostProfile();

    title.setText ("VELTHA", juce::dontSendNotification);
    styleLabel (title, 22.0f, colours::accent);
    hostBadge.setText ("in " + host.name + "  ·  exports " + host.exportExtension.toUpperCase() + " "
                       + juce::String (host.exportBitDepth) + "-bit  ·  middle C = C" + juce::String (host.middleCOctave),
                       juce::dontSendNotification);
    styleLabel (hostBadge, 12.0f, colours::text);
    styleLabel (status, 12.0f, colours::dim, juce::Justification::centredRight);
    styleLabel (info, 13.0f, colours::text);
    styleLabel (rootLabel, 13.0f, colours::accent, juce::Justification::centred);
    styleLabel (footer, 12.0f, colours::dim);
    footer.setText (hostBadge.getText() + "   ·   "
                        + (host.printHowTo.isEmpty() ? host.tips[0] : host.tips[0] + "   ·   " + host.printHowTo),
                    juce::dontSendNotification);
    hostBadge.setVisible (false);
    footer.setTooltip (host.tips.joinIntoString ("\n"));

    for (auto* c : std::initializer_list<juce::Component*> { &title, &hostBadge, &status, &info, &rootLabel, &footer,
                                                             &rescanButton, &addFolderButton, &revealButton, &deepToggle,
                                                             &search, &sortBox, &keyBox, &scaleBox,
                                                             &categoryList, &soundList,
                                                             &prevButton, &nextButton, &playButton, &randomButton,
                                                             &favButton, &exportButton, &rootDown, &rootUp, &rootAuto,
                                                             &autoAudition, &oneShot, &reverse, &keyTrack, &tuneGrid,
                                                             &keyboard, &placeButton, &undoPlaceButton,
                                                             &clearPlaceButton, &gridBox, &placeInfo,
                                                             &spaceToggle, &motionBox, &roomBox })
        addAndMakeVisible (c);

    waveform = std::make_unique<Waveform> (proc);
    addAndMakeVisible (*waveform);

    // header
    deepToggle.setToggleState (library.isDeepScan(), juce::dontSendNotification);
    deepToggle.setTooltip ("Also search every app and framework on the Mac for short sounds");
    deepToggle.onClick = [this] { library.setDeepScan (deepToggle.getToggleState()); };
    rescanButton.onClick = [this] { library.rescan(); };
    revealButton.setTooltip ("Open the folder exports go to");
    revealButton.onClick = [this]
    {
        auto f = proc.getHostProfile().exportFolder;
        f.createDirectory();
        f.startAsProcess();
    };
    addFolderButton.setTooltip ("Add any folder of samples to browse alongside the Mac sounds");
    addFolderButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Add a sound folder",
                                                       juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [this] (const juce::FileChooser& fc)
                              {
                                  if (fc.getResult().isDirectory())
                                      library.addUserFolder (fc.getResult());
                              });
    };

    // filters
    search.setTextToShowWhenEmpty ("Search sounds...", colours::dim);
    search.onTextChange = [this] { refreshFilter(); };
    search.onReturnKey = [this] { soundList.grabKeyboardFocus(); };

    sortBox.addItemList ({ "Sort: Category", "Sort: Name", "Sort: Pitch", "Sort: Length" }, 1);
    sortBox.setSelectedId (1, juce::dontSendNotification);
    sortBox.onChange = [this] { refreshFilter(); };

    keyBox.addItem ("Any key", 1);
    for (int i = 0; i < 12; ++i)
        keyBox.addItem (noteNames[i], i + 2);
    keyBox.setSelectedId (1, juce::dontSendNotification);
    keyBox.setTooltip ("Only show sounds whose pitch fits your song's key");
    keyBox.onChange = [this] { refreshFilter(); };

    scaleBox.addItemList ({ "Major", "Minor", "Root only" }, 1);
    scaleBox.setSelectedId (1, juce::dontSendNotification);
    scaleBox.onChange = [this] { refreshFilter(); };

    categoryModel = std::make_unique<CategoryModel> (*this);
    soundModel = std::make_unique<SoundModel> (*this);
    categoryList.setModel (categoryModel.get());
    soundList.setModel (soundModel.get());
    categoryList.setRowHeight (24);
    soundList.setRowHeight (24);
    categoryList.setColour (juce::ListBox::backgroundColourId, colours::panel);
    soundList.setColour (juce::ListBox::backgroundColourId, colours::panel);
    soundList.setWantsKeyboardFocus (true);

    // transport
    prevButton.onClick = [this] { step (-1); };
    nextButton.onClick = [this] { step (1); };
    playButton.onClick = [this] { proc.preview(); };
    randomButton.setTooltip ("Surprise me (R)");
    randomButton.onClick = [this] { randomSound(); };
    favButton.setTooltip ("Star this sound (F)");
    favButton.onClick = [this] { if (auto* e = selectedEntry()) library.toggleFavourite (e->file); };
    exportButton.setTooltip ("Render the sound as heard to the export folder (or just drag it out)");
    exportButton.onClick = [this] { exportSelected(); };

    autoAudition.setToggleState (true, juce::dontSendNotification);
    tuneGrid.setToggleState (proc.tuneExportsToGrid, juce::dontSendNotification);
    tuneGrid.setTooltip ("Nudge exported sounds so their pitch lands exactly on a note (removes the cents)");
    tuneGrid.onClick = [this] { proc.tuneExportsToGrid = tuneGrid.getToggleState(); };

    // print-to-track
    placeButton.setTooltip ("Drop the current sound at the DAW's playhead. It plays in sync on this track; "
                            + host.printHowTo + "  (P)");
    placeButton.onClick = [this] { placeHere(); };
    undoPlaceButton.onClick = [this] { proc.undoLastPlacement(); };
    clearPlaceButton.onClick = [this] { proc.clearPlacements(); };
    gridBox.addItemList ({ "Free", "Bar", "1/4", "1/8", "1/16" }, 1);
    gridBox.setTooltip ("Snap placed sounds to this grid");
    gridBox.setSelectedId (3, juce::dontSendNotification);
    styleLabel (placeInfo, 12.0f, colours::dim);
    placeInfo.setMinimumHorizontalScale (0.7f);

    rootDown.onClick = [this] { proc.setRootMidi (std::round (proc.getRootMidi()) - 1.0f); };
    rootUp.onClick   = [this] { proc.setRootMidi (std::round (proc.getRootMidi()) + 1.0f); };
    rootAuto.setTooltip ("Use the detected pitch, so each key plays its real note");
    rootAuto.onClick = [this] { proc.resetRootToDetected(); };

    oneShot.setTooltip ("On: the whole sound plays on every hit. Off: it stops when you let go.");
    keyTrack.setTooltip ("On: keys play the sound chromatically. Off: every key plays it at its own pitch.");

    styleKnob (gain, gainL, "Gain", *this);
    styleKnob (attack, attackL, "Attack", *this);
    styleKnob (release, releaseL, "Release", *this);
    styleKnob (tune, tuneL, "Transpose", *this);
    styleKnob (fine, fineL, "Fine", *this);

    gainA    = std::make_unique<SA> (proc.apvts, "gain", gain);
    attackA  = std::make_unique<SA> (proc.apvts, "attack", attack);
    releaseA = std::make_unique<SA> (proc.apvts, "release", release);
    tuneA    = std::make_unique<SA> (proc.apvts, "tune", tune);
    fineA    = std::make_unique<SA> (proc.apvts, "fine", fine);
    oneShotA = std::make_unique<BA> (proc.apvts, "oneshot", oneShot);
    reverseA = std::make_unique<BA> (proc.apvts, "reverse", reverse);
    keyTrackA= std::make_unique<BA> (proc.apvts, "keytrack", keyTrack);

    // Space
    radar = std::make_unique<Radar> (proc);
    addAndMakeVisible (*radar);
    spaceToggle.setTooltip ("Put the sound in 3D around your head with Apple's binaural renderer. Use headphones!");
    motionBox.addItemList ({ "Fixed", "Orbit", "Scatter", "Rise" }, 1);
    motionBox.setTooltip ("Fixed: stays put.  Orbit: circles your head in time with the song.  "
                          "Scatter: every hit lands somewhere new.  Rise: spirals up over your head after each hit.");
    roomBox.addItemList ({ "Small Room", "Medium Room", "Large Room", "Medium Hall", "Large Hall", "Plate", "Cathedral" }, 1);
    roomBox.setTooltip ("The space the sound lives in");

    for (auto [s, l, name] : { std::tuple<juce::Slider*, juce::Label*, const char*> { &azS, &azL, "Angle" },
                               { &elS, &elL, "Height" }, { &distS, &distL, "Distance" },
                               { &widthS, &widthL, "Width" }, { &speedS, &speedL, "Speed" }, { &ambS, &ambL, "Ambience" } })
    {
        styleKnob (*s, *l, name, *this);
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 14);
    }
    speedS.setTooltip ("Bars per trip around your head (Orbit / Rise)");
    ambS.setTooltip ("How much of the room you hear");

    spaceA  = std::make_unique<BA> (proc.apvts, "space", spaceToggle);
    motionA = std::make_unique<CA> (proc.apvts, "motion", motionBox);
    roomA   = std::make_unique<CA> (proc.apvts, "room", roomBox);
    azA     = std::make_unique<SA> (proc.apvts, "azimuth", azS);
    elA     = std::make_unique<SA> (proc.apvts, "elevation", elS);
    distA   = std::make_unique<SA> (proc.apvts, "distance", distS);
    widthA  = std::make_unique<SA> (proc.apvts, "width", widthS);
    speedA  = std::make_unique<SA> (proc.apvts, "speed", speedS);
    ambA    = std::make_unique<SA> (proc.apvts, "ambience", ambS);

    // input / output
    for (auto* s : { &inputS, &outputS })
    {
        s->setSliderStyle (juce::Slider::LinearBar);
        s->setColour (juce::Slider::trackColourId, colours::accent.withAlpha (0.35f));
        s->setColour (juce::Slider::textBoxTextColourId, colours::text);
        addAndMakeVisible (*s);
    }
    inputS.setTextValueSuffix (" dB in");
    outputS.setTextValueSuffix (" dB out");
    inputS.setTooltip ("Level of the track's own audio coming in");
    outputS.setTooltip ("Overall output level. A safety limiter stops it ever clipping.");
    inputS.setVisible (VelthaProcessor::isFxVariant());
    inputA  = std::make_unique<SA> (proc.apvts, "input", inputS);
    outputA = std::make_unique<SA> (proc.apvts, "output", outputS);
    inputS.setTextValueSuffix (" dB in");
    outputS.setTextValueSuffix (" dB out");
    meter = std::make_unique<Meter> (proc);
    meter->setTooltip ("Output level. Orange = the limiter is catching peaks; turn Out down a little.");
    addAndMakeVisible (*meter);

    // 61 keys (C2-C7 in Logic/Ableton names), like a standard controller
    keyboard.setAvailableRange (36, 96);
    keyboard.setOctaveForMiddleC (host.middleCOctave);
    keyboard.setLowestVisibleKey (36);
    keyboard.setScrollButtonsVisible (false);
    keyboard.clearKeyMappings();               // Veltha does its own musical typing (below)
    keyboard.setWantsKeyboardFocus (false);

    // Musical typing: play from the computer keyboard, like Logic.
    //   A W S E D F T G Y H U J K O L P ; '  = notes,  Z / X = octave,  C / V = velocity
    addAndMakeVisible (typingToggle);
    addAndMakeVisible (typingInfo);
    typingToggle.setToggleState (true, juce::dontSendNotification);
    typingToggle.setTooltip ("Play with your computer keyboard: A-' are the white keys, W E T Y U O P the black keys. "
                             "Z/X = octave down/up, C/V = softer/harder. Press ` to switch on/off.");
    typingToggle.onClick = [this] { releaseTypingNotes(); refreshTypingInfo(); grabKeyboardFocus(); };
    styleLabel (typingInfo, 11.0f, colours::dim);
    refreshTypingInfo();

    library.addChangeListener (this);
    proc.addChangeListener (this);

    if (auto s = proc.getCurrentSample())
        selectedPath = s->file.getFullPathName();

    refreshEntries();
    refreshSoundInfo();
    refreshPlaceInfo();

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (900, 830, 1800, 1400);
    setSize (1040, 840);
    startTimerHz (30);
}

VelthaEditor::~VelthaEditor()
{
    releaseTypingNotes();
    library.removeChangeListener (this);
    proc.removeChangeListener (this);
    categoryList.setModel (nullptr);
    soundList.setModel (nullptr);
    setLookAndFeel (nullptr);
}

//==============================================================================
void VelthaEditor::paint (juce::Graphics& g)
{
    g.fillAll (colours::bg);
    g.setColour (colours::panel);
    g.fillRect (getLocalBounds().removeFromTop (48));
}

void VelthaEditor::resized()
{
    auto r = getLocalBounds();

    auto header = r.removeFromTop (48).reduced (12, 8);
    title.setBounds (header.removeFromLeft (110));
    revealButton.setBounds (header.removeFromRight (74).reduced (2));
    addFolderButton.setBounds (header.removeFromRight (78).reduced (2));
    rescanButton.setBounds (header.removeFromRight (70).reduced (2));
    deepToggle.setBounds (header.removeFromRight (100).reduced (2));
    header.removeFromRight (8);
    meter->setBounds (header.removeFromRight (8).reduced (0, 2));
    header.removeFromRight (4);
    outputS.setBounds (header.removeFromRight (104).reduced (0, 3));
    if (inputS.isVisible())
    {
        header.removeFromRight (4);
        inputS.setBounds (header.removeFromRight (96).reduced (0, 3));
    }
    status.setBounds (header.reduced (8, 0));

    footer.setBounds (r.removeFromBottom (22).reduced (12, 2));
    auto keysArea = r.removeFromBottom (78).reduced (12, 4);
    auto typingArea = keysArea.removeFromLeft (128);
    typingToggle.setBounds (typingArea.removeFromTop (26));
    typingInfo.setBounds (typingArea);
    keyboard.setBounds (keysArea);
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 36.0f);   // 36 white keys = 61-key keyboard

    r.reduce (12, 8);

    // right: the loaded sound + sampler controls
    auto right = r.removeFromRight (300);
    r.removeFromRight (10);

    info.setBounds (right.removeFromTop (40));
    waveform->setBounds (right.removeFromTop (96));
    right.removeFromTop (6);

    auto transport = right.removeFromTop (30);
    const int tw = transport.getWidth() / 5;
    prevButton.setBounds (transport.removeFromLeft (tw).reduced (2));
    playButton.setBounds (transport.removeFromLeft (tw).reduced (2));
    nextButton.setBounds (transport.removeFromLeft (tw).reduced (2));
    randomButton.setBounds (transport.removeFromLeft (tw).reduced (2));
    favButton.setBounds (transport.reduced (2));
    right.removeFromTop (6);

    auto rootRow = right.removeFromTop (28);
    rootDown.setBounds (rootRow.removeFromLeft (30).reduced (2));
    rootAuto.setBounds (rootRow.removeFromRight (56).reduced (2));
    rootUp.setBounds (rootRow.removeFromRight (30).reduced (2));
    rootLabel.setBounds (rootRow);
    right.removeFromTop (6);

    auto knobs = right.removeFromTop (92);
    const int kw = knobs.getWidth() / 5;
    for (auto [s, l] : { std::pair<juce::Slider*, juce::Label*> { &gain, &gainL }, { &attack, &attackL },
                         { &release, &releaseL }, { &tune, &tuneL }, { &fine, &fineL } })
    {
        auto k = knobs.removeFromLeft (kw);
        l->setBounds (k.removeFromTop (16));
        s->setBounds (k);
    }
    right.removeFromTop (4);

    auto toggles1 = right.removeFromTop (26);
    oneShot.setBounds (toggles1.removeFromLeft (toggles1.getWidth() / 3));
    reverse.setBounds (toggles1.removeFromLeft (toggles1.getWidth() / 2));
    keyTrack.setBounds (toggles1);
    auto toggles2 = right.removeFromTop (26);
    autoAudition.setBounds (toggles2.removeFromLeft (100));
    tuneGrid.setBounds (toggles2);
    right.removeFromTop (6);
    exportButton.setBounds (right.removeFromTop (32).reduced (2));
    right.removeFromTop (6);
    auto placeRow = right.removeFromTop (30);
    clearPlaceButton.setBounds (placeRow.removeFromRight (52).reduced (2));
    undoPlaceButton.setBounds (placeRow.removeFromRight (52).reduced (2));
    gridBox.setBounds (placeRow.removeFromRight (72).reduced (2));
    placeButton.setBounds (placeRow.reduced (2));
    placeInfo.setBounds (right.removeFromTop (30));

    right.removeFromTop (4);
    auto spaceHead = right.removeFromTop (26);
    spaceToggle.setBounds (spaceHead.removeFromLeft (90));
    motionBox.setBounds (spaceHead.removeFromLeft (90).reduced (2, 1));
    roomBox.setBounds (spaceHead.reduced (2, 1));
    auto spaceBody = right.removeFromTop (150);
    radar->setBounds (spaceBody.removeFromLeft (112).reduced (4));
    const int cw = spaceBody.getWidth() / 3, chh = spaceBody.getHeight() / 2;
    int idx = 0;
    for (auto [s, l] : { std::pair<juce::Slider*, juce::Label*> { &azS, &azL }, { &elS, &elL }, { &distS, &distL },
                         { &widthS, &widthL }, { &speedS, &speedL }, { &ambS, &ambL } })
    {
        juce::Rectangle<int> k (spaceBody.getX() + (idx % 3) * cw, spaceBody.getY() + (idx / 3) * chh, cw, chh);
        l->setBounds (k.removeFromTop (12));
        s->setBounds (k);
        ++idx;
    }

    // left: categories
    categoryList.setBounds (r.removeFromLeft (190));
    r.removeFromLeft (10);

    // middle: search + list
    auto filters = r.removeFromTop (28);
    scaleBox.setBounds (filters.removeFromRight (96).reduced (2, 0));
    keyBox.setBounds (filters.removeFromRight (90).reduced (2, 0));
    sortBox.setBounds (filters.removeFromRight (130).reduced (2, 0));
    search.setBounds (filters.reduced (0, 0).withTrimmedRight (6));
    r.removeFromTop (6);
    soundList.setBounds (r);
}

//==============================================================================
void VelthaEditor::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (source == &library)
        refreshEntries();
    else
    {
        refreshSoundInfo();
        refreshPlaceInfo();
    }
}

void VelthaEditor::timerCallback()
{
    radar->repaint();
    meter->update();
    if (! hasKeyboardFocus (true) || ! isShowing())
        releaseTypingNotes();
    if (++statusTick % 8 != 0)
        return;

    auto s = library.getStatus();
    if (proc.getHostBpm() > 0.0)
        s << "  ·  " << juce::String (proc.getHostBpm(), 1) << " BPM";
    status.setText (s, juce::dontSendNotification);
}

void VelthaEditor::refreshEntries()
{
    entries = library.snapshot();

    std::map<juce::String, int> counts;
    int favCount = 0;
    for (auto& e : entries)
    {
        counts[e.category.upToFirstOccurrenceOf (" / ", false, false)]++;
        if (e.category.contains (" / "))
            counts[e.category]++;
        if (library.isFavourite (e.file))
            ++favCount;
    }

    categories.clear();
    categories.add ("All  (" + juce::String ((int) entries.size()) + ")");
    categories.add ("Favourites  (" + juce::String (favCount) + ")");
    for (auto& [name, n] : counts)
        categories.add ((name.contains (" / ") ? "    " : "") + name + "  (" + juce::String (n) + ")");

    categoryList.updateContent();
    categoryList.repaint();
    refreshFilter();
}

bool VelthaEditor::fitsKey (const SoundEntry& e) const
{
    const int key = keyBox.getSelectedId() - 2;
    if (key < 0)
        return true;
    if (! e.isPitched())
        return false;

    const int pc = ((juce::roundToInt (e.detectedMidi) - key) % 12 + 12) % 12;
    switch (scaleBox.getSelectedId())
    {
        case 1:  return pc == 0 || pc == 2 || pc == 4 || pc == 5 || pc == 7 || pc == 9 || pc == 11;
        case 2:  return pc == 0 || pc == 2 || pc == 3 || pc == 5 || pc == 7 || pc == 8 || pc == 10;
        default: return pc == 0;
    }
}

void VelthaEditor::refreshFilter()
{
    const auto query = search.getText().trim().toLowerCase();
    const auto cat = category.trim();

    visible.clear();
    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto& e = entries[(size_t) i];

        if (cat == "Favourites")
        {
            if (! library.isFavourite (e.file)) continue;
        }
        else if (cat != "All" && e.category != cat && ! e.category.startsWith (cat + " / "))
        {
            continue;
        }

        if (query.isNotEmpty() && ! e.name.toLowerCase().contains (query) && ! e.category.toLowerCase().contains (query))
            continue;

        if (! fitsKey (e))
            continue;

        visible.push_back (i);
    }

    const int sort = sortBox.getSelectedId();
    std::stable_sort (visible.begin(), visible.end(), [&] (int a, int b)
    {
        const auto& x = entries[(size_t) a];
        const auto& y = entries[(size_t) b];
        switch (sort)
        {
            case 2:  return x.name.compareNatural (y.name) < 0;
            case 3:  return (x.isPitched() ? x.detectedMidi : 1000.0f) < (y.isPitched() ? y.detectedMidi : 1000.0f);
            case 4:  return x.lengthSeconds < y.lengthSeconds;
            default: return false; // library order = category, then name
        }
    });

    soundList.updateContent();

    // keep the current sound selected if it is still listed
    suppressSelection = true;
    soundList.deselectAllRows();
    for (int row = 0; row < (int) visible.size(); ++row)
    {
        if (entries[(size_t) visible[(size_t) row]].file.getFullPathName() == selectedPath)
        {
            soundList.selectRow (row, true, true);
            break;
        }
    }
    suppressSelection = false;
    soundList.repaint();
}

void VelthaEditor::refreshSoundInfo()
{
    auto s = proc.getCurrentSample();
    waveform->setSample (s);
    const auto& host = proc.getHostProfile();

    if (s == nullptr)
    {
        info.setText ("Choose a sound from the list", juce::dontSendNotification);
        rootLabel.setText ({}, juce::dontSendNotification);
        return;
    }

    juce::String detected = s->detectedMidi >= 0.0f ? "pitch " + host.noteNameWithCents (s->detectedMidi)
                                                    : "no clear pitch";
    info.setText (s->name + "\n" + detected + "  ·  "
                  + juce::String ((double) s->buffer.getNumSamples() / s->sampleRate, 2) + "s",
                  juce::dontSendNotification);
    rootLabel.setText ("Plays original pitch at " + host.noteNameWithCents (proc.getRootMidi()),
                       juce::dontSendNotification);
}

const SoundEntry* VelthaEditor::selectedEntry() const
{
    const int row = soundList.getSelectedRow();
    if (juce::isPositiveAndBelow (row, (int) visible.size()))
        return &entries[(size_t) visible[(size_t) row]];
    return nullptr;
}

void VelthaEditor::loadEntry (const SoundEntry& e, bool audition)
{
    selectedPath = e.file.getFullPathName();
    if (proc.loadSound (e.file, e.analysed ? e.detectedMidi : -1.0f) && audition)
        proc.preview();
}

void VelthaEditor::selectVisibleRow (int row, bool audition)
{
    if (! juce::isPositiveAndBelow (row, (int) visible.size()))
        return;
    suppressSelection = true;
    soundList.selectRow (row);
    suppressSelection = false;
    loadEntry (entries[(size_t) visible[(size_t) row]], audition);
}

void VelthaEditor::step (int delta)
{
    if (visible.empty())
        return;
    const int n = (int) visible.size();
    const int row = soundList.getSelectedRow();
    selectVisibleRow (row < 0 ? 0 : ((row + delta) % n + n) % n, true);
}

void VelthaEditor::randomSound()
{
    if (! visible.empty())
        selectVisibleRow (juce::Random::getSystemRandom().nextInt ((int) visible.size()), true);
}

void VelthaEditor::exportSelected()
{
    auto f = proc.exportCurrent (proc.tuneExportsToGrid);
    if (f.existsAsFile())
    {
        f.revealToUser();
        status.setText ("Exported " + f.getFileName(), juce::dontSendNotification);
    }
}

void VelthaEditor::placeHere()
{
    static const double grids[] = { 0.0, -1.0, 1.0, 0.5, 0.25 };
    double grid = grids[juce::jlimit (0, 4, gridBox.getSelectedId() - 1)];
    if (grid < 0.0) // one bar, from the host's time signature
        grid = proc.getBarLengthQuarters();

    const double at = proc.placeAtPlayhead (grid);
    if (at < 0.0)
        placeInfo.setText (proc.wrapperType == juce::AudioProcessor::wrapperType_Standalone
                               ? "Standalone has no song timeline - drag the sound into your DAW instead."
                               : "Pick a sound, then press Place (the host hasn't reported a playhead yet).",
                           juce::dontSendNotification);
    else
        refreshPlaceInfo();
}

void VelthaEditor::refreshPlaceInfo()
{
    const int n = proc.getNumPlacements();
    placeInfo.setText (n == 0 ? juce::String ("Move the DAW playhead, then Place. Placed sounds play on this track.")
                              : juce::String (n) + " placed on this track. " + proc.getHostProfile().printHowTo,
                       juce::dontSendNotification);
    undoPlaceButton.setEnabled (n > 0);
    clearPlaceButton.setEnabled (n > 0);
}

bool VelthaEditor::shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails&,
                                                         juce::StringArray& files, bool& canMoveFiles)
{
    auto f = proc.exportCurrent (proc.tuneExportsToGrid);
    if (! f.existsAsFile())
        return false;
    files.add (f.getFullPathName());
    canMoveFiles = false;
    return true;
}

namespace { const char* typingKeys = "awsedftgyhujkolp;'"; }

void VelthaEditor::refreshTypingInfo()
{
    const auto& host = proc.getHostProfile();
    const bool on = typingToggle.getToggleState();
    typingInfo.setText (on ? host.noteName ((float) typingBase) + " - " + host.noteName ((float) typingBase + 17)
                               + "   vel " + juce::String (typingVelocity) + "\nZ X octave  C V velocity"
                           : juce::String ("R random  F fav  P place"),
                        juce::dontSendNotification);
    keyboard.setTypingRange (typingBase, typingBase + 17, on);

    // keep the played range in view
    if (typingBase < keyboard.getLowestVisibleKey() || typingBase + 17 > 96)
        keyboard.setLowestVisibleKey (juce::jlimit (36, 60, typingBase - (typingBase % 12)));
}

void VelthaEditor::releaseTypingNotes()
{
    for (size_t i = 0; i < typingHeld.size(); ++i)
        if (typingHeld[i])
        {
            proc.keyboardState.noteOff (1, typingBase + (int) i, 0.0f);
            typingHeld[i] = false;
        }
}

bool VelthaEditor::keyStateChanged (bool)
{
    if (! typingToggle.getToggleState() || search.hasKeyboardFocus (true))
        return false;

    bool used = false;
    for (size_t i = 0; i < typingHeld.size(); ++i)
    {
        const bool down = juce::KeyPress ((int) typingKeys[i], 0, 0).isCurrentlyDown()
                          && ! juce::ModifierKeys::getCurrentModifiers().isCommandDown();
        if (down != typingHeld[i])
        {
            const int note = typingBase + (int) i;
            if (down) proc.keyboardState.noteOn (1, note, (float) typingVelocity / 127.0f);
            else      proc.keyboardState.noteOff (1, note, 0.0f);
            typingHeld[i] = down;
            used = true;
        }
        used = used || down;
    }
    return used;
}

bool VelthaEditor::keyPressed (const juce::KeyPress& k)
{
    if (search.hasKeyboardFocus (true))
        return false;

    const auto ch = juce::CharacterFunctions::toLowerCase (k.getTextCharacter());

    if (ch == '`')                                   { typingToggle.triggerClick(); return true; }
    if (k == juce::KeyPress::spaceKey)               { proc.preview(); return true; }
    if (k == juce::KeyPress::rightKey)               { step (1); return true; }
    if (k == juce::KeyPress::leftKey)                { step (-1); return true; }
    if (ch == '/')                                   { search.grabKeyboardFocus(); return true; }

    if (typingToggle.getToggleState() && ! k.getModifiers().isCommandDown())
    {
        auto shift = [this] (int semis)
        {
            releaseTypingNotes();
            typingBase = juce::jlimit (24, 96, typingBase + semis);
            refreshTypingInfo();
        };
        if (ch == 'z') { shift (-12); return true; }
        if (ch == 'x') { shift (12);  return true; }
        if (ch == 'c') { typingVelocity = juce::jmax (1, typingVelocity - 20);   refreshTypingInfo(); return true; }
        if (ch == 'v') { typingVelocity = juce::jmin (127, typingVelocity + 20); refreshTypingInfo(); return true; }
        if (ch != 0 && juce::String (typingKeys).containsChar (ch))
            return true;   // a note key: handled in keyStateChanged
        return false;
    }

    if (ch == 'r')                                   { randomSound(); return true; }
    if (ch == 'f')                                   { favButton.triggerClick(); return true; }
    if (ch == 'p')                                   { placeHere(); return true; }
    return false;
}
