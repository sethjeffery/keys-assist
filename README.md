# Keys Assist for MainStage

Play backing tracks, generate evolving pads, and switch MIDI sequences live in MainStage.

[**Download Keys Assist 1.0.2 for macOS**](https://github.com/sethjeffery/keys-assist/releases/download/v1.0.2/Keys-Assist-1.0.2.pkg) · Intel and Apple silicon · macOS 11 or later

Open the installer and leave **Auto-Pad Generator Examples** checked to try Generative Pad. When Finder reveals the concert in **Music → MainStage**, double-click it to open it.

## Use the plug-ins in your own concert

- **Multitrack Playback** plays recordings once or loops them and crossfades between them. Add it under **AU Instruments → Keys Assist**, select a key, and choose **Assign audio**. Press Play to start from the beginning, or clear **Loop** to play the recording once. [Playback guide](docs/DEVELOPMENT.md#playing) · [Example recordings](https://github.com/sethjeffery/keys-assist/releases/download/v0.3.1/Soaking-Pads-Sea-of-Glass.zip)
- **Generative Pad** sends notes and modulation to a software instrument. Add it under **MIDI FX → Audio Units → Keys Assist**, choose a preset, select **Manual**, and turn on **Run**. [Generative Pad guide](docs/PAD_PLAYER_V2.md)
- **Arranger** plays MIDI sequences and lets you switch sections live. Add it from the same **MIDI FX** menu, draw notes in a section, and start MainStage’s transport. [Arranger guide](docs/ARRANGER.md)

If a plug-in is missing, select it in MainStage’s **Plug-In Manager** and choose **Reset & Rescan Selection**.

## Source

The code is licensed under [AGPLv3](LICENSE). The [latest release](https://github.com/sethjeffery/keys-assist/releases/latest) includes the complete source with JUCE. [Build instructions](docs/DEVELOPMENT.md) · [Third-party notices](LICENSES)
