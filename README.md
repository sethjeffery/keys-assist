# Keys Assist for MainStage

Play backing tracks, generate evolving pads, and switch MIDI sequences live in MainStage.

[**Download Keys Assist 1.0.2 for macOS**](https://github.com/sethjeffery/keys-assist/releases/download/v1.0.2/Keys-Assist-1.0.2.pkg) · Intel and Apple silicon · macOS 11 or later

Open the installer and leave **Auto-Pad Generator Examples** checked to try Generative Pad. When Finder reveals the concert in **Music → MainStage**, double-click it to open it.

## Plug-in guides

| Plug-in | What you can do | MainStage slot |
| --- | --- | --- |
| [Multitrack Playback](docs/multitrack-playback.md) | Play a backing track once, repeat a loop, or crossfade between recordings. | Instrument |
| [Generative Pad](docs/generative-pad.md) | Create evolving pads, drones, and melodies with a software instrument. | MIDI FX |
| [Arranger](docs/arranger.md) | Draw MIDI parts, automate controllers, and switch sections live. | MIDI FX |

[Example recordings for Multitrack Playback](https://github.com/sethjeffery/keys-assist/releases/download/v0.3.1/Soaking-Pads-Sea-of-Glass.zip)

If a plug-in is missing, select it in MainStage’s **Plug-In Manager** and choose **Reset & Rescan Selection**.

## Source

Modulator is also available in source builds. Add it as a MIDI FX to generate MIDI CC with Random, LFO, and Envelope modulators. Add the controllers you need in the Modulation tab. Each LFO has tempo sync, phase offset, and inversion. Envelope lengths follow the host meter and tempo. First note triggers when the held MIDI note count goes from zero to one, and Every note triggers on each note-on. Its Global tab controls playback mode, tempo sync, fade-in, output channel, and CC pass-through.

The code is licensed under [AGPLv3](LICENSE). The [latest release](https://github.com/sethjeffery/keys-assist/releases/latest) includes the complete source with JUCE. [Keys Assist Developer Guide](docs/keys-assist-developer-guide.md) · [Third-party notices](LICENSES)
