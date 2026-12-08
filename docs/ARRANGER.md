# Arranger

Arranger is the third independent component in this project: a JUCE AU MIDI processor, `aumi Arng PdPl`, bundle `com.padplayer.arranger`. It generates MIDI for the instrument immediately downstream. The existing Player and Generator identities and sources are unchanged.

![Arrangements tab](arranger.png)

![Global tab](arranger-global.png)

## Build and install

```sh
rtk proxy cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
rtk proxy cmake --build build --target Arranger_AU ArrangerTests ArrangerEditingTests ArrangerAUProbe -j 6
rtk proxy ctest --test-dir build --output-on-failure
rtk proxy ./build/ArrangerAUProbe "$PWD/build/Arranger_artefacts/Release/AU/Arranger.component" "$PWD/build/ArrangerProbeState.bin"
rtk proxy codesign --force --sign - build/Arranger_artefacts/Release/AU/Arranger.component
rtk proxy ditto build/Arranger_artefacts/Release/AU/Arranger.component "$HOME/Library/Audio/Plug-Ins/Components/Arranger.component"
rtk proxy auval -v aumi Arng PdPl
```

The AU probe uses the state fixture written by ArrangerTests; running tests through CTest writes it in `build/`. Default architecture follows the CMake configuration. This is a local development build, without Developer ID notarization.

In MainStage, add **MIDI FX > Keys Assist > Arranger** above an instrument. Use host transport for synchronized instances. All instances must receive the same triggers and host PPQ, tempo, and meter. If transport/PPQ is unavailable, host mode stays stopped. Manual mode provides a BPM control and a play/stop button in the header, with no cross-instance synchronization guarantee. Run always restores Off.

## Editing and playing

- Up to eight named, stable numbered arrangement slots; each contains 1–64 bars, up to 256 notes and eight CC automation lanes. Add and Duplicate create new slots. Clear empties a slot for reuse. Delete removes a slot; Add reuses its stable number. Drag a section row to reorder the list; the drop target is highlighted. Dragging preserves slot IDs, mappings and playback, and does not queue the dragged section. The full-width Add+ button sits above the section list. Duplicate, Clear and Delete sit together in the arrangement header. Click the arrangement name to rename it; the list updates as you type. Stable slot IDs remain internal. The list shows names on the left and learned trigger note names on the right.
- Click an arrangement to select it for editing and request playback. Shift-click edits without changing playback. Teal indicates playing, amber indicates queued, and blue indicates editing when neither playing nor queued. Row icons distinguish inactive, playing and queued arrangements.
- Default **Live: early / next bar** mode jumps immediately only during the first two meter beats of the current set’s first bar, preserving the position inside the current global bar. Later requests switch on the next global bar. The two-beat window uses the meter denominator: two eighth notes in 6/8. Immediate, Next beat, and strict Next bar are also available. Next beat uses the meter beat, not always a quarter note. Strict quantized modes use the boundary strictly after the request, treating positions within 1e-9 quarter notes of a boundary as exactly on it. The latest request replaces the queue.
- Select a section and click **Learn** to bind the next MIDI note on any channel, or replace its existing binding. The first click always arms Learn, even if a trigger is already assigned. The learning gesture is consumed without switching playback. While waiting, click Learn again to cancel and clear the binding; Escape also clears it. Learning works with transport stopped and with MIDI-only callbacks containing no audio frames. Triggers display note names (middle C = C4) and remain stored as MIDI note numbers. Learning an already-assigned note moves it to the selected section. Both trigger note-on and its matching note-off are consumed. Set identical mappings in every instance. Ordinary performance notes and CC have independent pass-through toggles; other MIDI is preserved. Already-forwarded note-offs continue to pass if note filtering is changed while notes are held.
- **Next** defaults to Loop. Select another slot to switch there at the end of the arrangement. Explicit queued requests take priority. This requested automatic behavior extends the original brief's live-only section model.
- The piano-roll ruler follows the host meter, horizontal scroll and zoom. Notes light up while the playhead crosses them. Scroll horizontally for later bars and vertically for other pitches; the keyboard stays aligned. Pinch over the note or controller area to zoom horizontally around the gesture position (25%–800%). Click a piano key to audition its note at the current Velocity value; hold it to sustain and release to stop. A fast tap that falls entirely between audio blocks still produces a brief 50 ms audition. Dragging across keys switches notes. Audition works with transport stopped, follows global channel/transpose, and bypasses the note pass-through filter. Releasing the key or closing the editor releases the audition; it never edits the arrangement. Click to add a note at the current Velocity value, and keep dragging to set its duration. Drag an existing note's body to move it, or its right edge to resize it. The edge shows a horizontal resize cursor. Delete/Backspace or right-click removes the selected note. The current arrangement name, Length, Next, Quantize, Velocity, Learn and Clear controls sit above the editors. Note opacity scales from 50% at velocity 1 to 100% at velocity 127, including selected notes. Velocity edits the selected note; Clear empties the selected arrangement's notes and CC nodes.
- Quantize provides whole, half, quarter, eighth, sixteenth, eighth/sixteenth triplets, and dotted eighth values at 960 PPQ. Notes store integer ticks rather than seconds. Note ends may extend beyond a loop; repeated same-pitch/channel notes cut and retrigger because MIDI 1 has no individual note IDs.
- New arrangements start with no CC lanes and a collapsed automation graph. The CC Automation panel supports up to eight lanes of 128 nodes each per arrangement. Use + and − to add or remove a lane, the right-hand menu to select a lane, and the CC number next to the header to assign a controller (0–119). Other lanes appear dimmed behind the selected lane. Click to add nodes, drag to move/change them, and Delete/Backspace or right-click to remove them. Playback interpolates continuously, including from the final node back to the first at the loop boundary. Each lane is sampled at 200 Hz and emits MIDI when its integer value changes. Older single-CC arrangements open with their original lane. Drag the divider about 100 pixels up or down to redistribute height inside the fixed window. Dragging down enlarges the note viewport and shrinks the controller editor; dragging up does the reverse. Note rows retain their pitch scale and the keyboard stays aligned.
- Host meter takes precedence; absent host meter always uses 4/4. Meter changes release generated notes and restart safely. Constant meter during a song is recommended.
- Offset ranges from -300 to +300 ms. Negative advances playback; positive delays it. It shifts generated notes, CC, and generated section boundaries together, using the current tempo. Input trigger timestamps stay on the host timeline. Identical offsets are necessary for aligned multi-instance output. An advance cannot predict a live trigger before it arrives.
- **Global** contains the output MIDI Channel, transition policy, clock mode/manual BPM, MIDI pass-through, the horizontal offset slider, and transpose from -12 to +12 semitones. Channel applies to every generated note and CC across all arrangements. Changing it releases notes on the previous channel before retriggering on the new one. Incoming performance MIDI keeps its original channel. Older concert state adopts the first enabled section's channel as the global setting. Transpose affects generated notes only, preserving stored note pitches and incoming performance MIDI. Changing transpose releases held generated notes before retriggering the new pitches. Notes transposed outside MIDI 0–127 are omitted.
- Every transport start/restart begins at the arrangement's first beat, independent of the host's starting PPQ or partial-bar position. Subsequent live transitions still use global host bar/beat boundaries. Starter presets and the redundant song-name field have been removed.

Complete song content, mappings, settings, and names are embedded in versioned concert state. No external song files are needed.

## MainStage mapping

Arranger exposes 25 AU parameters. Map the global Output MIDI Channel, Transpose, Offset, Transition, Clock, Manual BPM, Manual Run, Pass Notes, and Pass CC controls through MainStage’s screen-control parameter mapping.

Each of the eight stable slots exposes **Section N Select** and **Section N Active**, including slots that have not been added yet. Map a button to Select (On/1 requests the section; Off/0 does nothing). Select reads On for the queued section, or the current section when nothing is queued. **Active** is a read-only 0/1 playback indicator: it turns on only when that section is actually playing, and all Active indicators turn off when transport stops or the plug-in is bypassed. Deleted and unused slots ignore selection and report Off. Names and slot IDs stay fixed when arrangements are renamed or reordered. Selection and playback feedback follow GUI requests, learned MIDI triggers, and automatic Next transitions as well as host mappings.

Global parameter changes update the editor, playback, and saved concert state. Manual Run still restores Off; section request/feedback parameters are transient. Existing concert state remains compatible. After installing an updated component, reload the plug-in or rescan it in MainStage’s Plug-In Manager if the new parameter list is not visible. Native AU checks verify parameter discovery, write access, and selection/active feedback; the MainStage mapping interface still needs hands-on validation.

## Implementation and checks

`Source/Arranger/Engine.h` implements musical-time scheduling, note lifetimes, global-boundary transitions, looping and CC interpolation. The processor follows the established Generator AU setup. Three fixed snapshots with an atomic reader slot let producers validate directly into an unpublished buffer and publish edits without audio-thread mutexes, snapshot allocation, or object destruction. Producers are serialized off the audio thread. Note clicks no longer copy entire song objects through the GUI stack or rebuild the full control layout. Revision counters replace raw struct/padding comparisons, so playback polling does not spuriously refresh selection. Audition commands cross to the audio thread atomically; colliding sequencer notes are suppressed during audition and restored at their original velocity on release if still held. Audio processing uses fixed note/voice/node limits; snapshot changes apply at the next block.

`Tests/Arranger/ProcessorTests.cpp` checks global transitions across independent 128/512-sample instances with different pattern lengths; sample-offset triggers; boundary tolerance; replacement and repeated sections; early jumps; auto-next; stop/discontinuity release; MIDI filtering; CC interpolation; state round trips and bounds; loop-spanning repeated notes; delay; tempo changes; concurrent edits; transport starts at zero/nonzero/near-boundary PPQ; learned-trigger capture and persistence; host-meter fallback; transpose and held-note release; and editor click-drag creation, edge resizing, deletion, pinch zoom, immediate renaming, tabs, fixed-window split limits in both directions, Learn from the editor button with an existing binding and stopped/zero-frame MIDI input, Learn toggle/Escape clearing, drag reorder in both directions and rejected outside drops without triggering playback, global channel routing/state migration and old-channel note releases, CC editing and rendering.

`Tests/Arranger/AUProbe.cpp` instantiates the compiled Audio Unit, restores an arrangement through ClassInfo, supplies host tempo/PPQ/meter/transport callbacks, renders, and checks MIDI note-on/off balance, CC output and incoming keyboard note-on/off delivery while transport is stopped. The five CTest suites pass, including both existing plugins. The compiled AU probe passes with 41 generated note-ons, 41 note-offs, 6,502 CC messages, and 8,000 transport queries. Apple AU validation also passes for the locally signed, installed Arranger component. MainStage rehearsal remains a separate check.

`ArrangerEditingTests` exercises 3,000 add/delete, right-click delete, drag, velocity, CC, timer and rendering operations while a separate audio thread plays. It has a 30-second timeout. For additional checking:

```sh
rtk proxy cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DARRANGER_SANITIZERS=ON
rtk proxy cmake --build build --target ArrangerTests ArrangerEditingTests -j 6
rtk proxy env UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 MallocScribble=1 MallocGuardEdges=1 ctest --test-dir build -R 'Arranger(Tests|EditingTests)' --output-on-failure
```

This enables UndefinedBehaviorSanitizer for Arranger and its tests. Disable `ARRANGER_SANITIZERS` and rebuild before building/installing the AU. AddressSanitizer could not be used on this machine: its runtime deadlocked in macOS dyld/malloc initialization before entering the test. The reported MainStage editing crash has not been reproduced or matched to a recent crash report; the editing changes and stress checks do not prove that exact crash is eliminated.

## Validation limits and next work

MainStage instrument routing, concert reopen, controller hardware, and an extended live rehearsal still require hands-on validation. Automated AU hosting is not a claim that MainStage has been tested.

Slot numbers remain fixed when the list is reordered. Dedicated configurable drum-lane labels, undo/redo, arrangement-file import/export, and host parameter automation are not implemented. These are useful next editor improvements. One CC lane is supported per arrangement. Editing a sounding note does not rewrite its already-scheduled note-off; new note data takes effect on subsequent onsets. Very short notes with multiple instances should be profiled at the intended audio buffer size before live use.

Sample Player is not modified. Future synchronized audio section switching requires its own section model and sample-accurate global-boundary handling using the same trigger convention; no inter-plugin synchronization is claimed today.
