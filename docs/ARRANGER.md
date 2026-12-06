# Arranger

Arranger is the third independent component in this project: a JUCE AU MIDI processor, `aumi Arng PdPl`, bundle `com.padplayer.arranger`. It generates MIDI for the instrument immediately downstream. The existing Player and Generator identities and sources are unchanged.

![Arranger editor](arranger.png)

## Build and install

```sh
rtk proxy cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
rtk proxy cmake --build build --target Arranger_AU ArrangerTests ArrangerAUProbe -j 6
rtk proxy ctest --test-dir build --output-on-failure
rtk proxy ./build/ArrangerAUProbe "$PWD/build/Arranger_artefacts/Release/AU/Arranger.component" "$PWD/build/ArrangerProbeState.bin"
rtk proxy codesign --force --sign - build/Arranger_artefacts/Release/AU/Arranger.component
rtk proxy ditto build/Arranger_artefacts/Release/AU/Arranger.component "$HOME/Library/Audio/Plug-Ins/Components/Arranger.component"
rtk proxy auval -v aumi Arng PdPl
```

The AU probe uses the state fixture written by ArrangerTests; running tests through CTest writes it in `build/`. Default architecture follows the CMake configuration. This is a local development build, without Developer ID notarization.

In MainStage, add **MIDI FX > Seth Jeffery > Arranger** above an instrument. Use host transport for synchronized instances. All instances must receive the same triggers and host PPQ, tempo, and meter. If transport/PPQ is unavailable, host mode stays stopped. Manual mode and its BPM/Run controls allow experimentation, with no cross-instance synchronization guarantee. Run always restores Off.

## Editing and playing

- Up to eight named, stable numbered arrangement slots; each contains 1–64 bars, up to 256 notes and 128 controller nodes. Add and Duplicate create new slots. Clear empties a slot for reuse. Delete removes a slot; Add reuses its stable number. Up/Down reorder the displayed list without changing slot IDs, mappings, or playback order. Click the song or arrangement name to rename it. Slot numbers are the stable internal IDs.
- Click an arrangement to select it for editing and request playback. Shift-click edits without changing playback. Teal indicates playing, amber indicates queued, and blue indicates editing when neither playing nor queued. Status text also reports playing and queued slots. Cancel queue removes a pending request.
- Default **Live: early / next bar** mode jumps immediately during the first two meter beats, preserving the position inside the current global bar. Later requests switch on the next global bar. The two-beat window uses the meter denominator: two eighth notes in 6/8. Immediate, Next beat, and strict Next bar are also available. Next beat uses the meter beat, not always a quarter note. Strict quantized modes use the boundary strictly after the request, treating positions within 1e-9 quarter notes of a boundary as exactly on it. The latest request replaces the queue. Restart requests the selected slot again using this same transition policy.
- Each slot's Trigger note accepts a MIDI note number on any channel; -1 disables it. Both trigger note-on and its matching note-off are consumed. Set identical mappings in every instance. Duplicate mappings choose the first slot. Ordinary performance notes and CC have independent pass-through toggles; other MIDI is preserved. Already-forwarded note-offs continue to pass if note filtering is changed while notes are held.
- **Next** defaults to Loop. Select another slot to switch there at the end of the arrangement. Explicit queued requests take priority. This requested automatic behavior extends the original brief's live-only section model.
- The default piano-roll viewport spans two octaves and one bar. Scroll horizontally for later bars and vertically for other pitches; the keyboard stays aligned. Zoom supports 50%, 100%, 200%, and 400%. Click to add a note, drag its body to move it, or drag its right edge to resize it. The edge shows a horizontal resize cursor. Delete/Backspace or right-click removes the selected note. Velocity edits the selected note; Channel sets its output channel and the default channel for new notes and CC.
- Quantize provides whole, half, quarter, eighth, sixteenth, eighth/sixteenth triplets, and dotted eighth values at 960 PPQ. Notes store integer ticks rather than seconds. Note ends may extend beyond a loop; repeated same-pitch/channel notes cut and retrigger because MIDI 1 has no individual note IDs.
- The graph under the piano roll is one CC lane per arrangement. Click to add nodes, drag to move/change them, and Delete/Backspace or right-click to remove them. Playback interpolates continuously, including from the final node back to the first at the loop boundary. CC is sampled at 200 Hz and emitted when its integer value changes. Choose controller 0–119 to avoid channel-mode messages.
- Host meter takes precedence; the fallback supports 4/4, 3/4, 6/8, 2/4, 5/4, and 7/8. Meter changes release generated notes and restart safely. Constant meter during a song is recommended.
- Offset ranges from -300 to +300 ms. Negative advances playback; positive delays it. It shifts generated notes, CC, and generated section boundaries together, using the current tempo. Input trigger timestamps stay on the host timeline. Identical offsets are necessary for aligned multi-instance output. An advance cannot predict a live trigger before it arrives.
- Twelve original drum, bass, and melodic starters are editable. Adding a starter to occupied content uses a new slot; if all eight slots are occupied, it refuses instead of overwriting notes.

Complete song content, mappings, settings, and names are embedded in versioned concert state. No external song files are needed.

## Implementation and checks

`Source/Arranger/Engine.h` implements musical-time scheduling, note lifetimes, global-boundary transitions, looping and CC interpolation. The processor follows the established Generator AU setup. Three fixed snapshots with an atomic reader slot let producers publish validated edits without audio-thread mutexes, snapshot allocation, or object destruction. Producers are serialized off the audio thread. Audio processing uses fixed note/voice/node limits; snapshot changes apply at the next block.

`Tests/Arranger/ProcessorTests.cpp` checks global transitions across independent 128/512-sample instances with different pattern lengths; sample-offset triggers; boundary tolerance; replacement and repeated sections; early jumps; auto-next; stop/discontinuity release; MIDI filtering; CC interpolation; state round trips and bounds; loop-spanning repeated notes; delay; tempo changes; concurrent edits; and editor note creation, resizing, deletion, CC editing and rendering.

`Tests/Arranger/AUProbe.cpp` instantiates the compiled Audio Unit, restores an arrangement through ClassInfo, supplies host tempo/PPQ/meter/transport callbacks, renders, and checks MIDI note-on/off balance and CC output. The four CTest suites pass, including both existing plugins. The compiled AU probe passes with 41 generated note-ons, 41 note-offs, 6,502 CC messages, and 8,000 transport queries. Apple AU validation also passes for the locally signed, installed Arranger component. MainStage rehearsal remains a separate check.

## Validation limits and next work

MainStage instrument routing, concert reopen, controller hardware, and an extended live rehearsal still require hands-on validation. Automated AU hosting is not a claim that MainStage has been tested.

Slot numbers remain fixed when the list is reordered. Dedicated configurable drum-lane labels, undo/redo, arrangement-file import/export, and host parameter automation are not implemented. These are useful next editor improvements. One CC lane is supported per arrangement. Editing a sounding note does not rewrite its already-scheduled note-off; new note data takes effect on subsequent onsets. Very short notes with multiple instances should be profiled at the intended audio buffer size before live use.

Sample Player is not modified. Future synchronized audio section switching requires its own section model and sample-accurate global-boundary handling using the same trigger convention; no inter-plugin synchronization is claimed today.
