# Keys Assist for MainStage

Keys Assist contains three plug-ins for live music in MainStage.

- **12-Track Playback** plays recordings assigned to musical keys and crossfades between them. Long recordings stream from disk.
- **Generative Pad** is a MIDI effect that generates notes and modulation for a software instrument.
- **Arranger** is a transport-driven MIDI sequencer with live arrangement switching, a piano roll, and CC curves. See [Arranger setup and build instructions](docs/ARRANGER.md).

The Player instructions below refer to the published 0.3.1 release, which uses the original 12-Key Pad Player name. Current source builds produce `12-Track Playback.component`, `Generative Pad.component`, and `Arranger.component`. Current builds list all three plug-ins under **Keys Assist**. When updating from an older build, replace its bundle so MainStage sees one copy of each Audio Unit.

![PadPlayer interface](docs/padplayer.png)

## Downloads

| Download | What it contains |
| --- | --- |
| [**PadPlayer 0.3.1 — Apple Silicon**](https://github.com/sethjeffery/pad-player/releases/download/v0.3.1/PadPlayer-0.3.1-macOS-arm64.zip) | The Audio Unit component and installation instructions |
| [**Soaking Pads — Sea of Glass**](https://github.com/sethjeffery/pad-player/releases/download/v0.3.1/Soaking-Pads-Sea-of-Glass.zip) | Seven optional MP3 recordings, in A, B, C, D, E, F and G |
| [Release notes and all downloads](https://github.com/sethjeffery/pad-player/releases/tag/v0.3.1) | Source code, checksums and release details |

The instrument and recordings are separate downloads. You can use your own WAV, AIFF, FLAC or MP3 files instead.

## Before installing

- Use an **Apple Silicon Mac** (M1 or later) running MainStage natively. This download does not support Intel Macs or MainStage running under Rosetta.
- The binary targets **macOS 11 or later**. It has been tested on macOS 27.2.1 with MainStage 4.3.1; older macOS and MainStage versions have not been verified.
- This is an **unsigned, unnotarized development release**. macOS may block a plug-in downloaded from the internet. The manual approval procedure is described below.

## Install the Audio Unit

1. Quit MainStage.
2. Download and unzip **PadPlayer-0.3.1-macOS-arm64.zip**.
3. In Finder, choose **Go → Go to Folder…** (Shift–Command–G) and paste:

   ```text
   ~/Library/Audio/Plug-Ins/Components/
   ```

4. Create the folder if it does not exist. Copy **12-Key Pad Player.component** into it. Copy the whole component bundle, not the files inside it.
5. Reopen MainStage. On a software instrument channel strip, choose **AU Instruments → Custom Audio → 12-Key Pad Player**, then its stereo version.
6. If it is not listed, open MainStage’s **Settings → Plug-In Manager**, find PadPlayer, and use **Reset & Rescan Selection**. Restart MainStage if necessary.

### If macOS blocks the plug-in

Because this preview is not notarized, Gatekeeper may prevent MainStage from loading it. Attempt to load it first, then check **System Settings → Privacy & Security** for an approval option. Approve it only if you trust this release, then restart MainStage and rescan.

If macOS offers no approval option, stop and report the exact message in [Issues](https://github.com/sethjeffery/pad-player/issues). Do not disable Gatekeeper globally. See [Apple’s guidance on downloaded plug-ins](https://developer.apple.com/documentation/security/notarizing-macos-software-before-distribution).

## Set up your pads

1. If using the optional Soaking Pads download, unzip it and move the **Soaking Pads** folder to a permanent location, such as your Music folder. Avoid playing directly from Downloads, a cloud-only folder or removable storage.
2. Open PadPlayer’s **Editor** view in MainStage.
3. Click a key button, then **Assign audio**. Choose the recording for that key. The button changes to the recording’s filename; click it again to replace the file. File preparation happens in the background; hover over the file button to inspect loading or error messages.
4. Repeat for the keys you need. For the Soaking Pads bundle, match the final letter of each filename to its button:

   | Recording | Pad button |
   | --- | --- |
   | Sea of Glass - A.mp3 | A |
   | Sea of Glass - B.mp3 | B |
   | Sea of Glass - C.mp3 | C |
   | Sea of Glass - D.mp3 | D |
   | Sea of Glass - E.mp3 | E |
   | Sea of Glass - F.mp3 | F |
   | Sea of Glass - G.mp3 | G |

   Sharps and flats remain unassigned unless you add your own recordings.
5. Select a loaded key and click the **play triangle**. The button lights up and changes to a stop square.
6. Save your MainStage concert.

Assignments save **file locations**, not copies of the audio. Keep the recordings in the same place. On another Mac, copy the recordings and reassign files whose locations differ. Concerts reopen with playback stopped.

## Playing live

- **Switch key:** click a loaded key. PadPlayer crossfades from the current pad.
- **Add a pad while playing:** select an empty key and assign a recording. The current pad continues until the new recording is ready, then crossfades to it. If you select another key while loading, that newer selection takes priority.
- **Stop:** click the lit stop square. Playback fades smoothly to silence.
- **Crossfade:** sets the time used when changing keys.
- **Playback:** choose **Manual** (default) to use the Play/Stop button, or **Transport** to follow the host’s start/stop state. Transport mode hides the Play/Stop button and stays stopped when the host supplies no transport information. Switching modes stops playback until a manual start or the next host transport update.
- **Fade:** sets the play/stop fade duration, including host transport changes.
- **Volume:** adjusts the instrument’s output level.

The selected key has a bright outline. Unassigned keys have softer borders. Each key’s teal fill follows its actual audio level, including fading tails. PadPlayer reserves output headroom for overlapping pads, so set the MainStage channel-strip level during rehearsal.

Replacing a file that is already sounding waits until its voice is silent or playback stops. For predictable results, stop before replacing the recording on the current key.

## Control PadPlayer from MainStage buttons

Create or select your MainStage screen buttons, then map them to the PadPlayer parameters on its channel strip:

| Screen control | PadPlayer parameter |
| --- | --- |
| A, B, C, D, E, F, G buttons | **Pad A**, **Pad B**, **Pad C**, **Pad D**, **Pad E**, **Pad F**, **Pad G** |
| Play/stop button | **Start / Stop** |
| Volume knob or fader | **Volume** |
| Optional fade controls | **Crossfade (seconds)** and **Master fade (seconds)** |

In MainStage’s Edit view, select the screen control, enable **Map Parameter**, and select its PadPlayer parameter. To learn a parameter by interacting with the plug-in, click the matching PadPlayer key or its play/stop icon. Assign your physical controller to the screen control using MainStage’s Assignments & Mappings tools.

Pad switches act as a radio group: the selected key reports **On** and the others report **Off**. Releasing a momentary key button does not stop the pad. **Start / Stop** is a normal toggle: On plays; Off fades out. Selection stays synchronized when you use the editor, MIDI notes or mapped controls, even with the editor closed. Hardware lamp feedback depends on your controller and MainStage routing.

Enable **Trigger via MIDI note** (off by default) to select keys with notes from **any octave**, on any channel. Each note selects its matching pitch class: every C selects C, every C# selects C#, and so on. Note-offs do not stop the latched pad. MIDI **CC120 / All Sound Off** immediately silences it.

## Troubleshooting

- **No sound:** assign a valid recording, select its key, enable play, and check PadPlayer Volume and the MainStage channel-strip/output levels. Hover over the file button for loading errors.
- **A saved concert has missing audio:** put the files back in their original folder or reassign them, then save the concert again.
- **Clicks at loop points:** recordings loop as supplied. Prefer loop-edited WAV/AIFF/FLAC files; MP3 padding or mismatched endpoints can produce gaps or clicks.
- **Dropouts:** keep audio on a reliable local SSD and rehearse at your intended buffer size. A slow or unavailable drive can interrupt streaming.
- **New controls are missing after an update:** quit MainStage, replace the component, reopen and rescan it in Plug-In Manager.

Rehearse your full set with the actual recordings and audio interface before using a new release live.

## Licence and source

PadPlayer’s **code** is licensed under [AGPLv3](LICENSE). Copyright © 2026 Seth Jeffery. This does not grant a licence to the separately supplied audio recordings; rights in those recordings remain with their respective owners.

The release includes the [complete corresponding source](https://github.com/sethjeffery/pad-player/releases/download/v0.3.1/PadPlayer-0.3.1-source.zip), including the pinned JUCE dependency. For development and build instructions, see [DEVELOPMENT.md](docs/DEVELOPMENT.md). Third-party notices are in [LICENSES](LICENSES) and [NOTICE](NOTICE).

## Generative Pad

The Generator drives an existing instrument. See [build, setup, validation status and MainStage checklist](docs/PAD_PLAYER_V2.md). MainStage/Alchemy playback validation is still pending.
