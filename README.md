# Veltha — every sound on your Mac, as an instrument

The earth remembers what the empire edits.

Veltha finds every sound built into macOS: the alert "bloops", the UI clicks, the
iPhone-style alert tones and ringtones, the VoiceOver blips, and (with Deep scan on)
everything tucked inside apps and frameworks. It works out the pitch of each one,
and lets you browse, play, and drop them into any DAW.

**Free and open source (AGPL-3.0). Mac only.**

## Install it (the easy way)

1. Go to **[Releases](../../releases/latest)** and download **Veltha-…-mac.pkg**.
2. Double-click it and follow the steps.
3. If the Mac says it "can't be opened" or comes from an "unidentified developer": open
   **System Settings → Privacy & Security**, scroll down, click **Open Anyway**, and run it again.
4. Restart your music app and look for **Veltha**. In Logic it's under AU Instruments → Veltha.

That installs the **Veltha** and **Veltha FX** plugins (AU + VST3) and the two standalone apps
in Applications.

---

## 1. Where the Mac sounds live

| What | Folder |
|---|---|
| Classic alerts (Basso, Blow, Bottle, Frog, Funk, Glass, Hero, Morse, Ping, Pop, Purr, Sosumi, Submarine, Tink) | `/System/Library/Sounds` |
| System UI sounds (empty trash, screenshot, dock, volume…) | `/System/Library/Components/CoreAudio.component/Contents/SharedSupport/SystemSounds` |
| Newer alert tones | `/System/Library/PrivateFrameworks/ToneLibrary.framework/Versions/A/Resources/AlertTones` |
| Ringtones | `/System/Library/PrivateFrameworks/ToneLibrary.framework/Versions/A/Resources/Ringtones` |
| VoiceOver sounds | `/System/Library/PrivateFrameworks/ScreenReader.framework/Versions/A/Resources/Sounds` |
| Sounds you or your apps installed | `/Library/Sounds`, `~/Library/Sounds` |

To open one in Finder, choose **Go > Go to Folder…** (⇧⌘G) and paste the path.

## 2. Use them right now (no build needed)

This copies all of them into `~/Music/Mac System Sounds` as 24-bit WAVs, sorted into
folders, ready to drag into Ableton, Logic or anything else:

```bash
bash scripts/harvest-mac-sounds.sh
```

Options: `FORMAT=aif` for AIFF, `DEEP=1` to also dig through every app, `--list` to
just show what's where.

## 3. The plugin

One build makes two plugins (AU, VST3 and a standalone app):

| | Goes on | Use |
|---|---|---|
| **Veltha** | an instrument / MIDI track | browse, then play any sound from your keyboard, in tune |
| **Veltha FX** | an **audio** track | same browser; the track's own audio passes through and placed sounds play on top |

### What it does

- **Browser**: categories, search, favourites (★), sort by name, pitch or length.
  ↑/↓ scrolls with auto-play, **R** picks a random sound.
- **Knows each sound's pitch**: every sound is analysed, so the list shows e.g.
  `Glass  C5 +12c`. The sampler sets its root note from that, so pressing C plays a
  real C. The **key filter** (e.g. "A minor") shows only sounds that fit your song.
- **Sampler**: gain, attack, release, transpose, fine tune, one-shot/gate, reverse,
  key-track (turn it off for drum-pad style: every key plays the original pitch).
- **Drag out**: drag a sound from the list or the waveform onto any track. Veltha
  writes it out as you hear it (transposed, reversed, optionally snapped exactly onto
  the note) in the format your DAW prefers.
- **Put the audio on this track**: move the DAW playhead, press **Place at playhead**
  (or **P**), and the sound is pinned there, snapped to bar, 1/4, 1/8, 1/16 or free.
  Veltha plays every placed sound in time with the song from the track it's on, and
  saves them with your project. Freeze or bounce the track and they become a real
  audio region on that track. Veltha shows the steps for your DAW.

### Space 3D: immersive / binaural

Turn on **Space 3D** and put on headphones. Veltha places the sound around your head using
**Apple's own spatial audio renderer**, the engine behind Spatial Audio. It uses your
personalised head profile if you've set one up on iPhone (macOS 14 and later).

- **Fixed:** set the Angle, Height and Distance yourself.
- **Orbit:** circles your head, locked to the song's tempo (Speed = bars per lap).
- **Scatter:** every hit lands somewhere new around you.
- **Rise:** after each hit, the sound spirals up and over your head.
- **Width:** spreads the left and right of the sound apart. Mono sounds become two points.
- **Ambience + Room:** Apple's built-in room, from small room up to cathedral.

Most Mac sounds are **mono**, one single point of sound, which is exactly what 3D audio
wants: a point that can be placed anywhere.

The radar shows where the sound is. You're in the middle, facing up, and the dot gets
bigger and brighter as it rises above you. Every control can be automated in your DAW.
Drag-out and Export give you the **3D version** (with the reverb tail), marked "3D".

**With Logic's Dolby Atmos / binaural mixing:** Veltha's 3D output is already binaural
stereo. On a project in Atmos mode, put the Veltha track on a **stereo bed** (don't make it an
object), otherwise it gets made 3D a second time. Or turn Space 3D off and use Logic's
3D object panner instead.

### It adapts to the host

| Host | Exports | Saved to | Middle C | Turn placed sounds into audio |
|---|---|---|---|---|
| Ableton Live | WAV 24-bit | `User Library/Samples/Veltha` (shows in Live's browser) | C3 | Freeze Track → Flatten |
| Logic Pro | AIFF 24-bit | `~/Music/Veltha Sounds` | C3 | Bounce in Place (⌃B) → Replace |
| GarageBand | AIFF | `~/Music/Veltha Sounds` | C3 | Export / record to an audio track |
| FL Studio | WAV | `~/Music/Veltha Sounds` | C5 | Render / Consolidate |
| REAPER | WAV | `~/Music/Veltha Sounds` | C4 | Freeze to stereo |
| Bitwig | WAV | `~/Music/Veltha Sounds` | C3 | Bounce in Place / Freeze |
| Cubase / Nuendo | WAV | `~/Music/Veltha Sounds` | C3 | Render in Place |
| Studio One | WAV | `~/Music/Veltha Sounds` | C3 | Transform to Audio Track |
| Pro Tools | WAV | `~/Music/Veltha Sounds` | C3 | Commit |
| Standalone | WAV | `~/Music/Veltha Sounds` | C4 | n/a (drag out instead) |

Note names, the on-screen keyboard and the tips at the bottom follow the host too.

> **Why freeze/bounce instead of writing straight into the track?** AU and VST3
> plugins have no way to create audio regions in the host's timeline; only the DAW
> can. Veltha gets as close as a plugin can: drag-and-drop puts a file on any track,
> and Place at playhead makes the sound play on *this* track, so one freeze or bounce
> turns it into audio.

### Build it (on your Mac)

You need Xcode (or its Command Line Tools) and CMake (`brew install cmake`).

```bash
cmake -B build -G Xcode
```

```bash
cmake --build build --config Release
```

JUCE 8 is downloaded automatically. The plugins are installed into
`~/Library/Audio/Plug-Ins/Components` (AU) and `~/Library/Audio/Plug-Ins/VST3`;
the standalone app is in `build/Veltha_artefacts/Release/Standalone/`. Rescan
plugins in your DAW (Logic does it on launch) and look under **Veltha**.

Already have JUCE? Add `-DJUCE_PATH=/path/to/JUCE` to the first command.

### Play it from your computer keyboard (Musical Typing)

**Musical Typing** is on by default, like in Logic. The keys it covers are shaded on the
61-key on-screen keyboard.

| Key | Does |
|---|---|
| A S D F G H J K L ; ' | white keys |
| W E T Y U O P | black keys |
| Z / X | octave down / up |
| C / V | softer / harder (velocity) |
| ` | Musical Typing on/off |
| ↑ / ↓ | previous / next sound (auto-plays) |
| ← / → | step through sounds |
| Space | play the sound at its own pitch |
| / | search |
| R / F / P | random / favourite / place at playhead (when Musical Typing is off) |

In a DAW, click Veltha's window first so it gets the keys. If Logic's own Musical Typing
window is open, close it so the two don't fight over the keys.

### Levels

Every sound is evened out to a safe level when it loads, and a safety limiter (-1 dBFS)
on the output means Veltha can't clip. **Out** sets the overall level; the meter next to it
turns orange while the limiter is catching peaks. Veltha FX also has **In** for the
track's own audio.

Favourites, extra folders and the pitch cache live in
`~/Library/Application Support/Veltha/Veltha.settings`.

## License

Veltha is free software under the [GNU AGPL v3](LICENSE): use it, share it, change it.
If you share a changed version, share its source too. It is built with
[JUCE](https://juce.com), used under JUCE's AGPLv3 open-source license.

Veltha ships none of Apple's sounds. It finds the ones already on each person's own Mac.

## Making a new release

Change the version in `CMakeLists.txt` (`project(Veltha VERSION 0.1.1 ...)`) and push.
GitHub builds the installer and publishes it as a new release.
