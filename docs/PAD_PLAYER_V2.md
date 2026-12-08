# Generative Pad — generative MIDI FX

Generative Pad creates slow, pentatonic MIDI notes and expression for an existing MainStage instrument. It contains no synthesis, audio playback, instrument hosting or recorded pads. Its companion in the Keys Assist package is **Multitrack Playback**, an audio instrument that plays recordings. Both plug-ins retain their original Audio Unit identities.

## Build and install

Use macOS 11+, Xcode and CMake 3.22+. The repository pins JUCE 8.0.12; initialise the JUCE submodule if necessary. Use the Xcode SDK (this machine's default Command Line Tools SDK could not be linked by its selected compiler).

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_SYSROOT=/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk \
  -DCMAKE_OSX_ARCHITECTURES=arm64
cmake --build build --target PadPlayerV2_AU PadPlayerV2EngineTests PadPlayerV2ProcessorTests PadPlayerV2AUProbe -j 4
ctest --test-dir build --output-on-failure
```

For a fresh build, build `PadPlayerTests` too before running all CTest tests. Engine tests need only C++17; the processor/editor and AU tests need JUCE/macOS. Intel/universal binaries require a separate build and validation.

AU output: `build/PadPlayerV2_artefacts/Release/AU/Generative Pad.component`.

Quit MainStage before installing or replacing the component. Copy that whole bundle to `~/Library/Audio/Plug-Ins/Components/`, alongside Multitrack Playback. When upgrading, keep only one installed copy of each plug-in. The older generator bundle was named `Pad Player v2.component`. The development build is not Developer ID signed or notarized. In MainStage, use Plug-In Manager to rescan if needed, then look in a software instrument strip's **MIDI FX → Audio Units → Keys Assist → Generative Pad** menu. Do not load it in the instrument or audio-effect slot. Menu wording may vary by host version.

```sh
auval -v aumi PdV2 PdPl
build/PadPlayerV2AUProbe "$PWD/build/PadPlayerV2_artefacts/Release/AU/Generative Pad.component"
```

The probe loads the bundle's factory into a small native AU host and registers it only for that process. It needs permission to use the macOS Audio Component service; a restricted sandbox may return -3000 even for a valid component. The probe does not install the component or launch MainStage.

## Compatibility investigation and evidence

Apple identifies MIDI processors as [`kAudioUnitType_MIDIProcessor`](https://developer.apple.com/documentation/audiotoolbox/kaudiounittype_midiprocessor), FourCC `aumi`. Apple's [MainStage guide](https://help.apple.com/pdf/mainstage/en_US/mainstage-user-guide.pdf) documents third-party Audio Units MIDI plug-ins before the software instrument. [`kAudioUnitProperty_MIDIOutputCallback`](https://developer.apple.com/documentation/audiotoolbox/kaudiounitproperty_midioutputcallback) supplies MIDI events with offsets associated with the current render call; [`MIDIOutputCallbackInfo`](https://developer.apple.com/documentation/audiotoolbox/kaudiounitproperty_midioutputcallbackinfo) advertises that output to the host.

The actual vendored implementation was inspected:

- `JUCE/extras/Build/CMake/JUCEUtils.cmake`: `IS_MIDI_EFFECT` selects `kAudioUnitType_MIDIProcessor`; **`NEEDS_MIDI_OUTPUT`**, rather than `PRODUCES_MIDI_OUTPUT`, sets `JucePlugin_ProducesMidiOutput`.
- `JUCE/modules/juce_audio_plugin_client/juce_audio_plugin_client_AU_1.mm`: `Render` calls the processor even when incoming MIDI is empty. `pushMidiOutput` sends generated short MIDI messages, including CC, through the registered callback, with sample offsets. Its playhead reads the host callbacks, including transport state and tempo when supplied.
- V2 uses `IS_SYNTH FALSE`, `IS_MIDI_EFFECT TRUE`, `NEEDS_MIDI_INPUT TRUE`, `NEEDS_MIDI_OUTPUT TRUE`, explicit AU MIDI processor type, no processor audio buses. JUCE exposes the AU's required dummy output bus. No wrapper fork or native replacement is needed.
- V1 identity: `aumu Pd12 Cstm`, bundle `com.customaudio.padplayer`. V2 identity: `aumi PdV2 PdPl`, bundle `com.padplayer.v2.midifx`, version 2.0.0.

Validation on the development Mac:

| Check | Result |
| --- | --- |
| Minimal MIDI FX integration spike | AU compiled; native callback received one D note-on, matching off and CC11 without incoming MIDI |
| Full generator through native AU wrapper | Passed: 5 note-ons, 5 offs, 78 CC11 messages, 8,000 host transport queries |
| Apple `auval -v aumi PdV2 PdPl` | Passed |
| Engine, v2 processor/editor and v1 regression tests | Passed |
| MainStage MIDI FX menu / Alchemy audible output / CC11 mapping | **Not verified** |
| MainStage transport / multi-strip operation / concert reopen / patch switching | **Not verified** |

MainStage was installed and had an existing concert open. UI testing stopped when the application reported user activity. No existing concert patches were edited for this test. A successful build, native AU probe and AU validation do **not** establish MainStage compatibility. Complete the following checklist before live use.

## Alchemy setup and manual acceptance test

1. Create a disposable concert with a software instrument strip. Insert Alchemy in its instrument slot and choose a long pad with an audible amplitude sustain.
2. Insert Generative Pad in the strip's MIDI FX slot. Confirm that it is listed under Keys Assist and its custom editor opens.
3. Set **D** and load **Texture** in Performance, then set channel **1** in Global. Use the default keyboard selection in Performance and enable Modulator 1 on CC11. The notes are D/E/F#/A/B across octaves. A receiving patch must respond to the generated channel; test first with an omni instrument and no live keyboard.
4. Select **Transport**, start MainStage's transport and confirm generated-note activity and audible output without playing keys. Stop and confirm note releases (the patch's audio release tail may continue).
5. If MainStage supplies no usable playing state, the generator stays stopped in Transport mode. Select **Manual**, enable **Run** and verify operation while transport is stopped. Record this limitation for your host version; do not infer transport support from tempo alone.
6. Confirm that expression changes reach the instrument. Some patches ignore CC11. In Alchemy's Advanced modulation controls, select a suitable amplitude or performance-control destination and choose MIDI CC11 / Expression as its source, with a restrained amount. Exact labels and routing depend on the Alchemy version and preset. If using MainStage parameter mapping instead, explicitly learn incoming CC11 to the desired Alchemy amplitude/performance control and verify that this also receives MIDI generated inside the strip. Do not assume an external MIDI learn mapping sees internal MIDI FX output.

**Global → Fade In** sets the startup MIDI expression ramp (0–60 seconds, with 0 = Off). It runs when playback starts in either Host Transport or Manual mode. Stopping host transport during the fade releases generated notes and holds the last expression level. Resuming transport continues the fade. Map CC11 to the receiving instrument’s amplitude to hear the fade. An active CC11 modulator is scaled by the ramp, and without one the ramp rises to full expression.
7. To test modulation instead, change Modulator 1’s CC to 1 and use an instrument preset that responds to the modulation wheel.
8. Add three independent instrument strips as below. Each start uses a fresh random sequence. Confirm each strip runs and stops independently.
9. Save the test concert, close it and reopen. Confirm the controls and keyboard selection restore and Manual Run is Off. Transport mode follows a playing host on the first callback; it does not wait for an additional transport edge.
10. Rehearse repeated start/stop, root/pitch selection/drone locks/channel changes, transport restarts and jumps, bypass, patch changes, rate changes and input pass-through. When disabling pass-through, confirm previously forwarded notes and sustain still release.
11. Run at the actual live sample rate and 64/128-sample buffer for a full set. Listen for gaps, crowding, excessive controller movement and stuck notes. Test sustain-pedal use separately.

## Suggested three-strip concert

Use D major pentatonic throughout. These are starting settings for three independent strips.

| Strip | Chain | Range | Movement / Density |
| --- | --- | --- | --- |
| Drone | v2 → Alchemy warm analogue pad | Lock the low tonic | Any / 0–0 notes |
| Texture | v2 → Alchemy evolving atmospheric pad | Default selection | 5–15 s / 1–3 notes |
| Highlight | v2 → Kontakt or Alchemy glass/bell | Select upper pitches | 20–45 s / 0–1 notes |

Use a dedicated generated channel (for example channel 2) on each strip when a performer also feeds it. Configure the receiving instrument to accept it and keep performer notes on another channel. Channels may be reused on separate strips because instances have no shared state. Default channel 1 is convenient for initial testing, but does not isolate performer notes.

## Controls and behaviour

In MainStage Edit mode, select a screen button and map it to the corresponding **Root C** through **Root B** parameter on Generative Pad. These twelve switches latch on press. Releases leave the selected tonic in place, and the selected switch reports On for feedback. The **Root Key** choice is also available for a single control or existing automation.


Performance starts with 12 Root Key buttons and Sync. Global groups Playback Mode, Run and Fade In separately from Output MIDI Channel, Pass MIDI Notes, Pass MIDI CC and the MIDI root key controls. The initial selection is major pentatonic. Existing minor-pentatonic selections are carried forward as keyboard selections. Any key on the five-octave keyboard (MIDI notes 36–95) can be selected. Scroll horizontally to reach the outer octaves. The keyboard opens on the middle three octaves and labels each C using MIDI 60 = C4. Blue keys are selected, neutral keys are unselected, and teal keys are sounding. All generated notes use velocity 127.

- **MIDI Note Pass-through** controls incoming notes and other non-CC messages such as pitch bend. **MIDI CC Pass-through** controls incoming controller messages. Both default to On. Older concerts inherit their previous pass-through setting for both switches. Releases for previously forwarded notes and sustain-pedal-up remain available, and generated notes and modulators are independent of these switches.
- **Tonic from MIDI** listens for note-ons routed to the instance. Set **Tonic MIDI Channel** to a dedicated channel such as 16, and optionally choose a single octave (C4 is MIDI 60–71). Any octave maps notes by pitch class. Releasing the note leaves the selected tonic in place. **Consume Tonic Notes** keeps the matching notes from reaching the instrument while other input follows the pass-through switches. The listener works even with Note Pass-through off. To control several instances, route the same keyboard input to their MainStage strips and choose the same trigger channel and octave in each.
- **Movement** sets the random duration of each group of unlocked notes (0.1–60 s).
- **Space** sets the random rest after release (0–60 s). Locked drones continue through rests.
- **Chord Movement** is on by default. With it on, moving notes share a duration and rest. Turn it off to stagger voices and give each its own Movement and Space draws. Density controls how many moving voices are available. With one moving voice and Space off, the melody skips the previous pitch whenever another eligible pitch is available. Changing the checkbox restarts the moving voices and keeps drones held.
- **Sync** uses host BPM for Movement, Space and Modulator Wait and Glide. The dials show note divisions, including triplets (T) and dotted values (D). A value of 1 is one whole note. Space also has an Off position. Sync uses 120 BPM when the host supplies no tempo. Timing follows tempo from the start of playback or the last reset.
- **Load preset** in Performance and **AU Presets** in MainStage’s plug-in setting menu offer the same presets. Either menu replaces the saved keyboard selection and locks for all 12 roots and sets Movement, Space and Density. Choose Drone, Drone Low, Drone 1+5, or the major or minor pentatonic version of Texture, Texture Thick, Melody or Sprinkle. Texture uses C4–B4, Texture Thick uses F♯3–F5, and Melody and Sprinkle use G4–B5. Presets place each root’s pentatonic notes inside the same register. Loading a preset keeps the current root, Sync and Modulator settings.
- **Density** sets the random count of unlocked notes per group (0–8). Zero allows silence between groups or a drone-only setup. Locked notes are held independently of density.
- **Locks** appear below selected keys. Click the open lock to sustain that pitch across movement changes. Unlocking returns the pitch to the rotating group, while deselecting releases it and clears the lock. Playback stop releases all generated notes.
- **Copy to all** replaces the other roots’ keyboard maps with a transposed copy of the current root’s notes and locks. Notes that fall outside MIDI 36–95 are dropped.
- Each root has its own saved notes and locks. Switching roots recalls that root’s keyboard, including an empty selection. Range endpoints are saved for the instance. Older Drone settings migrate to locked pitches, while Texture and Highlight migrate to approximate movement and density ranges. The old style, movement, density and variation automation parameters were replaced and need to be remapped if used.

- **Modulator** has four independently enabled slots. Each has an editable CC number (0–119) and yellow range dials for Value, Wait and Glide. Drag either endpoint to adjust the range. Each new target draws a value from the Value range (0–127), a glide time from the Glide range (0.15–8 seconds), and an interval until the next target from the Wait range (0.25–60 seconds). The live output is shown beside each slot. Duplicate controllers use the first enabled slot. Stopping restores the midpoint of each enabled Value range. During a paused transport fade, CC11 instead holds its last value until transport resumes. Older saved Base and Depth settings become a Value range, while old Wait and Glide settings become fixed ranges. The older per-control automation mappings for these replaced parameters need to be remapped.
- Changing the output channel releases owned notes before restarting. Keyboard edits affect the edited pitches while other locked notes continue. Root changes recall the saved selection and locks for the new tonic. Each start uses a fresh random seed.
- Manual Run never auto-resumes from saved state. Switching to Manual with Run Off stops; Transport ignores Run. Mapped host buttons can control these parameters without the editor.

## Safety, limitations and troubleshooting

Generated ownership is bounded to the 60 keyboard pitches; there is no growing queue. Scheduling and expression run in the audio callback, without timers, allocation, I/O or locks in the engine. The editor only reads atomic feedback at 15 Hz. Input is copied into a preallocated 64 KiB MIDI buffer; traffic beyond that reserve (for example a large SysEx) can grow the buffer. Host blocks over ten seconds disable generation for that callback and release owned notes. Normal generated traffic is small. JUCE owns the outgoing buffer, which may also allocate under unusually dense MIDI traffic; its AU wrapper also uses its own input-MIDI lock. This is not a hard real-time guarantee for the entire host/wrapper stack.

Targeted generated note-offs are sent on stop, reconfiguration, bypass callbacks and the callback following a lifecycle reset. `releaseResources`, suspension, deletion and some patch changes have **no MIDI output callback**, so immediate delivery at those moments is impossible. Notes are retained for release if processing resumes; a host that destroys the processor must release its downstream instrument voices. Stop before removing/suspending a live instance. No unconditional All Notes Off/All Sound Off is sent.

Performer note-ons on an owned pitch/channel first release that generated voice, then pass through; held performer pitches are excluded from generation. This preserves event order but can audibly shorten the previous generated note. MIDI 1.0 has no independent identity for simultaneous equal pitch/channel notes; same-channel sustain, channel controllers and downstream MIDI transformations still affect both. CC11/CC7 also affect the whole channel. Use a separate channel for reliable separation; no claim of full isolation on shared channels is made. Pass-through preserves pitch bend, modulation and SysEx; it does not change scale/key. After pass-through is disabled, releases for previously tracked performer notes and sustain-pedal-up messages still pass for safety; new notes, pitch bend and modulation are filtered.

- **Not listed:** confirm the bundle location and architecture, rescan in Plug-In Manager, reopen MainStage, and check `auval` for the exact `aumi PdV2 PdPl` identity. Do not replace v1.
- **No output:** use Manual/Run, check a nonempty keyboard selection, channel routing, receiving instrument amplitude and strip mute/volume. Transport may be unavailable even when other host position data exists.
- **Expression does nothing:** confirm that the selected patch responds to CC11, then explicitly map a suitable modulation destination. Monitor MIDI independently when distinguishing mapping issues from generation.
- **Stuck notes:** stop v2 while it is still processing; verify sustain is up and avoid shared pitch/channel use. If an instrument was suspended or removed, use MainStage's own panic/reset deliberately. V2 never resets performer channels globally.
- **Musical refinement:** listen to each style solo, tune pitch selection and receiving-patch envelope first, then balance the three strips. Try lower density/depth before changing algorithms. Actual listening and MainStage performance tests remain necessary.

## Implementation and tests

`Source/V2/Engine/GenerativeEngine.h` contains the JUCE-independent scale utilities, PRNG, the range-driven scheduler, bounded note ownership and expression interpolation. `PluginProcessor.*` provides parameters, host/lifecycle handling, ordered MIDI merging and state. `PluginEditor.*` provides the compact dark editor, parameter attachments and atomic activity view. CMake adds separate v2 AU, engine-test, processor-test and native-probe targets and reuses the existing JUCE dependency/build configuration.

`Tests/V2/EngineTests.cpp` checks both scales/all roots/ranges, narrow and MIDI-boundary ranges, deterministic seeds, block-size equivalence, valid pitches, persistent drones, movement and density ranges, targeted release and sample-rate changes, performer collision and a simulated hour. `ProcessorTests.cpp` checks manual/transport, absent positions, playhead jumps, bypass/reprepare releases, MIDI ordering/pass-through, save/restore and editor rendering. `AUSpike.cpp` exercises the actual AU factory/render/output-callback path independently of MainStage. The original `Tests/ProcessorTests.cpp` remains the v1 regression suite.

Jump Bias (0–100%) limits the interval from the previous generated note. Low values keep melodies close, middle values suit texture chords, and high values allow sparkle across the selected range. If no available pitch fits, the nearest available pitch is used. Locked notes do not change the jump reference. The Modulation tab contains four modulators.

Velocity uses a min–max dial on the Performance tab (1–127, default 90–110). Each generated note, including a newly started locked note, receives an independent random velocity in that inclusive range. Set both endpoints equal for fixed velocity. The range is saved with the patch and exposed to host automation.
