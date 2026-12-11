# Generative Pad

Create evolving pads, drones, and sparse melodies by sending generated MIDI to an instrument such as Alchemy. The instrument on the same channel strip provides the sound.

[Get sound](#get-sound-in-mainstage) · [Shape the pad](#shape-the-pad) · [Add expression](#add-expression-or-a-fade-in) · [Change roots live](#change-roots-live) · [Troubleshoot](#troubleshoot)

![Generative Pad Performance tab with root buttons, preset menu, range controls, and a keyboard with selected and sounding notes](generative-pad.png)

## Get sound in MainStage

> **Try it first.** Leave **Keys Assist Examples** checked in the installer. Open the concert it places in **Music → MainStage** to hear a ready-made setup.

1. Add a **Software Instrument** strip in your concert. Load **Alchemy** in its instrument slot and choose a sustained pad sound.
2. In the strip’s **MIDI FX** slot, choose **Audio Units → Keys Assist → Generative Pad**.
3. Open **Performance**, choose a **Texture** preset from **Load preset**, then choose a **Root Key**.
4. Open **Global**, set **Playback Mode** to **Manual**, and enable **Run**. You should hear the pad without holding a key. Turn **Run** off to stop. The receiving instrument’s release tail may continue briefly.

Choose **Host Transport** in **Global** to follow MainStage’s transport. Use **Manual** if MainStage’s transport starts but Generative Pad stays idle. Manual Run restores off when reopening a concert.

## Shape the pad

| On the Performance tab | What to do |
| --- | --- |
| **Load preset** | Try **Drone** for a sustained anchor, **Texture** for moving chords, or **Melody** or **Sprinkle** for upper-register parts. Loading a preset replaces the keyboard selections and locks for all roots. |
| **Keyboard** | Click keys to choose the pitches that can play. Blue keys are available, teal keys are sounding. Scroll horizontally to reach more octaves. |
| **Locks** | Click a lock above a selected note to hold it as a drone. Unlock it to return it to the moving pool. |
| **Movement** and **Space** | Set the duration of moving notes and the rest after they release. Locked notes continue through rests. |
| **Density** | Set the number of moving notes. Use **0 notes** with one or more locked notes for a drone-only patch. |
| **Chord Movement** | Keep moving notes together as a chord, or turn it off to stagger their durations and rests. |
| **Jump Bias** and **Velocity** | Use lower Jump Bias for closer pitches and higher values for wider movement. Set Velocity’s variation to zero for a fixed velocity. |
| **Sync** | Choose a fixed musical division for Movement, Space, and modulator timing, using host tempo when available. |

Hover over or focus a dial to reveal its handles. Drag the inner dot to change the base value. Drag the outer dot in either direction to set variation, shown by the blue arc. Bring the outer dot back to the base position to reset variation to zero. With **Sync** enabled, timing dials use just the base division. Their variation settings return when you turn **Sync** off.

**Try three layers.** Put a low **Drone**, a middle-register **Texture**, and a high **Sprinkle** on separate software instrument strips. Choose the same root on all three, then balance their strip faders.

## Add expression or a fade-in

1. Open **Modulation** and enable one slot. Enter **11** for expression, or **1** for modulation wheel.
2. Set the **Value** range, how long to **Wait** between changes, and how long to **Glide** to a new value.
3. Choose an instrument patch that responds to that controller, or map the controller inside the receiving instrument. Check it by ear with the strip soloed.

For a gradual entrance, set **Global → Fade In**. It sends a CC11 expression ramp, so the receiving sound must respond to CC11. If the host transport stops mid-fade, CC11 holds its last value until playback restarts. The new fade starts from zero. Set the value to **Off** to disable it. If multiple enabled modulators use the same CC, the first slot takes precedence.

## Change roots live

Each root recalls its own keyboard selection and locks. Use the copy button beside the root buttons to transpose the current layout to all roots. Pitches outside the keyboard’s range are dropped.

| Method | Setup |
| --- | --- |
| MainStage screen buttons | In Edit mode, map each button to a **Root C** through **Root B** parameter. The selected root reports On. Use **Root Key** for a single mapped selector. |
| MIDI keyboard or controller | In **Global**, enable **Set Root Key from MIDI**. Choose a **Root Input Channel** and optionally a **Root Input Octave**. Enable **Consume Root Key Notes** if those notes should only change the root. |
| Several strips together | Route the same trigger input to each strip and use the same root input channel and octave. |

If you play through the same strip, use a separate **Output MIDI Channel** for generated notes where your receiving instrument supports it. Shared-channel expression and sustain affect both parts. **Pass MIDI Notes** and **Pass MIDI CC** control incoming MIDI.

## Troubleshoot

| Symptom | Check |
| --- | --- |
| Plug-in missing | Look in **MIDI FX** on a software instrument strip. Rescan **Generative Pad** in MainStage’s **Plug-In Manager**. |
| Activity but no sound | Check the receiving instrument, its MIDI channel, and the strip’s mute and volume. |
| No notes are generated | Try **Manual → Run**. Select some keyboard pitches and raise **Density**, or lock a selected pitch. |
| Modulation or Fade In seems inaudible | Confirm the instrument patch responds to the CC. CC11 expression may require a modulation assignment in the instrument. |
| A note hangs during a patch change | Stop the generator before switching or removing the strip. If needed, release sustain and use MainStage’s MIDI reset. |

[Keys Assist guide index](../README.md#plug-in-guides)
