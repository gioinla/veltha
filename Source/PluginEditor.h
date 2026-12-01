#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include <array>

// On-screen keyboard that shades the keys your computer keyboard is playing.
class TypingKeyboard : public juce::MidiKeyboardComponent
{
public:
    using juce::MidiKeyboardComponent::MidiKeyboardComponent;
    void setTypingRange (int lowNote, int highNote, bool active) { lo = lowNote; hi = highNote; on = active; repaint(); }

    void drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> area, bool isDown, bool isOver,
                        juce::Colour lineColour, juce::Colour textColour) override
    {
        juce::MidiKeyboardComponent::drawWhiteNote (note, g, area, isDown, isOver, lineColour, textColour);
        if (on && note >= lo && note <= hi && ! isDown)
        {
            g.setColour (juce::Colour (0xff5ad1b3).withAlpha (0.22f));
            g.fillRect (area.withTrimmedTop (area.getHeight() * 0.62f));
        }
    }

private:
    int lo = 60, hi = 77;
    bool on = true;
};

class VelthaEditor : public juce::AudioProcessorEditor,
                     public juce::DragAndDropContainer,
                     private juce::ChangeListener,
                     private juce::Timer
{
public:
    explicit VelthaEditor (VelthaProcessor&);
    ~VelthaEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // Dragging a row out of the plugin window renders it to a file and hands it to the DAW.
    bool shouldDropFilesWhenDraggedExternally (const juce::DragAndDropTarget::SourceDetails&,
                                               juce::StringArray& files, bool& canMoveFiles) override;

private:
    struct CategoryModel;
    struct SoundModel;
    class Waveform;
    class Radar;
    class Meter;

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void refreshEntries();
    void refreshFilter();
    void refreshSoundInfo();
    void selectVisibleRow (int row, bool audition);
    void loadEntry (const SoundEntry&, bool audition);
    void step (int delta);
    void randomSound();
    void exportSelected();
    void placeHere();
    void refreshPlaceInfo();
    const SoundEntry* selectedEntry() const;
    bool fitsKey (const SoundEntry&) const;

    VelthaProcessor& proc;
    SoundLibrary& library;

    std::vector<SoundEntry> entries;
    std::vector<int> visible;              // indices into entries
    juce::StringArray categories;
    juce::String category = "All";
    juce::String selectedPath;
    bool suppressSelection = false;
    int statusTick = 0;

    juce::LookAndFeel_V4 laf;

    juce::Label title, hostBadge, status, info, rootLabel, footer;
    juce::TextButton rescanButton { "Rescan" }, addFolderButton { "+ Folder" }, revealButton { "Exports" };
    juce::ToggleButton deepToggle { "Deep scan" };

    juce::TextEditor search;
    juce::ComboBox sortBox, keyBox, scaleBox;

    std::unique_ptr<CategoryModel> categoryModel;
    std::unique_ptr<SoundModel> soundModel;
    juce::ListBox categoryList, soundList;

    std::unique_ptr<Waveform> waveform;

    juce::TextButton prevButton { "<" }, nextButton { ">" }, playButton { "Play" },
                     randomButton { "Random" }, favButton { "Fav" }, exportButton { "Export" },
                     rootDown { "-" }, rootUp { "+" }, rootAuto { "Auto" },
                     placeButton { "Place at playhead" }, undoPlaceButton { "Undo" }, clearPlaceButton { "Clear" };
    juce::ComboBox gridBox;
    juce::Label placeInfo;
    juce::ToggleButton autoAudition { "Auto-play" }, oneShot { "One-shot" }, reverse { "Reverse" },
                       keyTrack { "Key-track" }, tuneGrid { "Snap exports to pitch" };

    juce::Slider gain, attack, release, tune, fine;
    juce::Label gainL, attackL, releaseL, tuneL, fineL;

    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SA> gainA, attackA, releaseA, tuneA, fineA;
    std::unique_ptr<BA> oneShotA, reverseA, keyTrackA;

    // Space (immersive / binaural)
    juce::ToggleButton spaceToggle { "Space 3D" };
    juce::ComboBox motionBox, roomBox;
    juce::Slider azS, elS, distS, widthS, speedS, ambS;
    juce::Label azL, elL, distL, widthL, speedL, ambL;
    std::unique_ptr<Radar> radar;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    std::unique_ptr<BA> spaceA;
    std::unique_ptr<CA> motionA, roomA;
    std::unique_ptr<SA> azA, elA, distA, widthA, speedA, ambA;

    juce::Slider inputS, outputS;
    std::unique_ptr<SA> inputA, outputA;
    std::unique_ptr<Meter> meter;

    TypingKeyboard keyboard;
    juce::ToggleButton typingToggle { "Musical Typing" };
    juce::Label typingInfo;
    int typingBase = 60, typingVelocity = 100;
    std::array<bool, 18> typingHeld {};
    void releaseTypingNotes();
    void refreshTypingInfo();
    bool keyStateChanged (bool isKeyDown) override;
    juce::TooltipWindow tooltips { this, 500 };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VelthaEditor)
};
