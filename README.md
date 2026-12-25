# Midi-Suite-android-X-windows-
uh pfaviz++ in android yay

# MIDI Suite

A MIDI player and visualizer, a soundfont combiner and a software synth in one app, for **Android** and **Windows**. It plays black MIDI too.

![The player](docs/player.png)

![The 3D view and its settings](docs/3d-view.png)

## Features

**Player**
- Falling notes drawn like Piano From Above, or a 3D view like MIDITrail
- Graphs of notes per second, polyphony and tempo, and a statistics box
- Anti-aliasing (SSAA) up to 4x4, and a frame rate limit from 10 to 360 or unlimited
- Video rendering with sound: MP4 on Android, and MP4, MKV, MOV or AVI on Windows
- Opens `.mid`, `.midi` and `.kar`, also packed as `.xz`, `.gz`, `.bz2`, `.zip`, `.7z`, `.rar` or `.tar`, even inside one another (`song.mid.xz.xz`)

**Soundfont Combiner**
- Merges SF2, SF2v2 and SFZ soundfonts, changes their bit depth, upscales and equalizes them

**OmniMIDI screen**
- Soundfont lists and synth settings, laid out like OmniMIDI's configurator
- On Android, other apps can play through the synth. On Windows, it can play from a MIDI input

## Install

Get the files from the Releases page.

| | Needs | How |
|---|---|---|
| **Android** | Android 7.0 or later | Open `MidiSuite.apk` and allow installing from this source |
| **Windows** | 64-bit Windows 10 or 11 | Unzip `MidiSuite-Windows.zip` and run `MidiSuite-Setup.exe` |

To render videos on Windows, put `ffmpeg.exe` ([ffmpeg.org](https://ffmpeg.org/download.html)) next to `MidiSuite.exe`, normally in `%LOCALAPPDATA%\Programs\MIDI Suite`. Android needs nothing extra.

A small soundfont and a demo song are included. Add your own soundfonts in **OmniMIDI > Lists editor**.

## Keys

| Key | Does | Key | Does |
|---|---|---|---|
| Space | Play or pause | Ctrl+O | Open a song |
| . | Stop | Ctrl+P | Preferences |
| Left / Right | Skip | Ctrl+T | 3D view |
| Up / Down | Playback speed | Ctrl+G | Graphs |
| Shift+Up / Down | Note speed | Ctrl+K | Show the keyboard |
| Alt+Up / Down | Volume | F11 | Full screen |

## Known limits

- Archives with a password or split into parts don't open.
- Songs can be up to 2 GB unpacked.
- Keep the Android app open while it renders a video.

## Building

On Ubuntu 24.04, `./build.sh` makes the APK and `windows/build.sh` the Windows installer. What to install first, and how the code is laid out, is in [DEVELOPING.md](DEVELOPING.md).

## Credits

MIDI Suite is a port of, or takes parts from:

- **PFAviz++** by flopp (MIT), itself based on [Piano From Above](https://github.com/brian-pantano/PianoFromAbove) by Brian Pantano
- **MIDITrail++**, a render plugin for [Zenith](https://github.com/arduano/Zenith-MIDI) by Arduano, after [MIDITrail](https://apps.apple.com/us/app/miditrail/id550882595) by WADA Masashi
- **Soundfont Combiner**
- [OmniMIDI](https://github.com/KeppySoftware/OmniMIDI), whose configurator the settings follow. None of its code is used, and this is not an official OmniMIDI release

## License

MIDI Suite's own code is under the [MIT License](LICENSE). Parts from others keep their own licences, listed in [THIRD-PARTY.md](THIRD-PARTY.md).
