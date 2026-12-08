# Keys Assist for MainStage

Three Audio Units for live performance on Intel and Apple silicon Macs.

| Plug-in | What it does |
| --- | --- |
| **12-Track Playback** | Loops recordings assigned to musical keys and crossfades between them. |
| **Generative Pad** | Generates notes and MIDI modulation for a software instrument. |
| **Arranger** | Sequences notes and MIDI CC with a piano roll and live section switching. |

## Install

1. Quit MainStage.
2. Download [**Keys Assist 1.0.0 for macOS**](https://github.com/sethjeffery/pad-player/releases/download/v1.0.0/Keys-Assist-1.0.0.pkg) and open the package. It requires macOS 11 or later and a compatible version of MainStage.
3. Leave **Auto-Pad Generator Examples** selected to install the example concert. The installer saves it in your **Music → MainStage** folder and reveals it in Finder. Double-click the concert to try Generative Pad.

The installer is signed with Developer ID. Apple notarization is pending, so macOS may block the download. [Apple's instructions for opening trusted software](https://support.apple.com/en-us/102445)

If an older install appears twice, move any old **12-Key Pad Player** or **Pad Player v2** component out of `~/Library/Audio/Plug-Ins/Components/`. If a plug-in is missing, open MainStage’s **Plug-In Manager** and choose **Reset & Rescan Selection**.

## Set up your own concert

- **12-Track Playback** goes in **AU Instruments → Keys Assist**. Open its editor, select a key, and choose **Assign audio**. Load a WAV, AIFF, FLAC, or MP3 and press Play. Select another loaded key to crossfade. Keep recordings in a stable location because the concert saves their paths. [Optional Sea of Glass test recordings](https://github.com/sethjeffery/pad-player/releases/download/v0.3.1/Soaking-Pads-Sea-of-Glass.zip) · [Playback and controller guide](docs/DEVELOPMENT.md#playing)
- **Generative Pad** goes in **MIDI FX → Audio Units → Keys Assist**, above a software instrument such as Alchemy. Choose a preset, select **Manual**, and turn on **Run**. [Generative Pad guide](docs/PAD_PLAYER_V2.md)
- **Arranger** goes in the same **MIDI FX** menu. Draw notes in a section and start MainStage’s transport. [Arranger guide](docs/ARRANGER.md)

## Licence and source

The code is licensed under [AGPLv3](LICENSE). The [release downloads](https://github.com/sethjeffery/pad-player/releases/tag/v1.0.0) include the complete corresponding source with the pinned JUCE dependency. See the [build instructions](docs/DEVELOPMENT.md) and [third-party notices](LICENSES). The separate Sea of Glass recordings retain their own rights.
