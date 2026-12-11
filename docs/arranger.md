# Arranger

Draw MIDI parts as sections, then loop them or switch between them live. Arranger sends notes and controller messages to the instrument on its MainStage strip.

[Get started](#make-your-first-section) · [Edit notes](#edit-notes-and-sections) · [Switch sections](#switch-sections-live) · [Add automation](#add-midi-automation) · [Map controls](#map-mainstage-controls)

![Arranger with a section list, piano roll, and CC11 automation curve](arranger.png)

## Make your first section

1. Add a **Software Instrument** strip and load a sound. A sustained patch makes it easy to hear note lengths.
2. In the strip’s **MIDI FX** slot, choose **Audio Units → Keys Assist → Arranger**.
3. Open **Arrangements** and select **Verse 1**. Set **Length** to **1 bar** and **Quantize** to **1/8**. Click and drag in the grid to draw a few notes.
4. In **Global**, set **Playback Mode** to **Host Transport**, then start MainStage’s transport. The section repeats when **Next** is set to **Loop**.

> **Audition without transport.** Click a piano-roll key to hear its pitch. To run the whole section independently, select **Manual**, set **Manual BPM**, and use the header Play button.

## Edit notes and sections

| To do this | Use this control |
| --- | --- |
| Draw a note | In **Draw** mode, click an empty cell and drag right to set its length. **Quantize** sets the editing grid. |
| Move or resize a note | Drag its body to move it or either edge to resize it in **Draw** mode. |
| Select and edit several notes | In **Select** mode, drag a box over the notes. Drag the selection to move it, or press Delete to remove it. |
| Copy notes | Command-drag a note or selection. Use Command-C and Command-V to paste at the copied positions. Copies are blocked if they would overlap an existing note on the same pitch. |
| Move beyond the current section | Drag notes past the right edge. Increase the number of bars to reveal them again. |
| Adjust velocity | Select a note and adjust **Velocity**. With no selection, use **New Note Velocity** to set the value for notes you draw next. |
| Delete a note | Select it and press Delete or Backspace, or right-click it. |
| See another pitch or bar | Scroll vertically for pitch and horizontally for time. Pinch over the editor to zoom in time. |
| See what’s playing | Enable **Follow Playback**. Manually scrolling or choosing another section to edit turns it off. |

Use **+** to add a section, the pencil to rename it, and **Duplicate** to make a variation. Press **Return** to confirm a rename, or press **Escape** or click away to cancel. Drag sections to reorder them while preserving their controller mappings. **Clear** empties a section. **Delete** removes its slot. An instance holds up to eight sections of up to 64 bars each.

## Switch sections live

During playback, click a section row’s **Play icon** to request it. Click the rest of the row to edit the section while the current one continues. While stopped, click a row to select it for playback, or Shift-click to edit only.

**Teal** marks playback, **amber** marks the queue, and **blue** marks the section you’re editing when it is neither playing nor queued. A newer request replaces the queue.

| Global → Section Transition | When it switches |
| --- | --- |
| **Live: early / next bar** | During the first two beats, it jumps immediately at the current position within the bar. Later requests wait for the next bar. |
| **Immediate** | On request. |
| **Next beat** | At the next beat in the host meter. |
| **Next bar** | At the next bar, even when you request a switch early in the current bar. |

Set **Next** to another section to chain them. A queued request takes priority. For several instances, use **Host Transport** and match their transition settings, timing offsets, and section triggers.

## Add MIDI automation

1. Click **+ Add CC Automation** and choose a controller such as **CC11** for expression. Configure the receiving instrument to respond to it.
2. Click the graph to add points and drag to adjust them. Select a lane in the picker to edit it, or use **−** to remove it.
3. Play the section to hear the curve. Arranger moves between points, including across the loop boundary. Drag the divider to give the graph more room.

## Map MainStage controls

- **Learn a MIDI note:** select a section, click **MIDI Learn**, and press the intended key. The trigger is consumed before it reaches the instrument. To clear an assignment, click the **Trigger** button and press Escape.
- **Request a section from a screen button:** map the button to **Section N Select** in MainStage Edit mode. On requests the slot. It reports the queued section, or the selected section when nothing is queued.
- **Select by name:** map a control to **Current Section**. Writing an available section value requests that section using Arranger’s transition setting. The display keeps the active section name when the transport stops. Selecting a section while stopped sets which section plays on restart.
- **Show what’s playing:** map an indicator to **Section N Active**. The indicator turns off when playback stops. The slot number stays fixed when you reorder sections.

![Arranger Global tab with output channel, section transition, playback mode, and timing controls](arranger-global.png)

Use **Global** to set the output channel, transpose generated notes, or adjust **Timing Offset**. Negative values advance the part and positive values delay it. **Pass Notes** and **Pass CC** apply to incoming MIDI. The concert saves your sections, automation, and mappings together.

## Troubleshoot

| Symptom | Check |
| --- | --- |
| MainStage’s transport moves but Arranger stays stopped | Try **Manual** and the header Play button. Host Transport requires MainStage to provide transport position. |
| The playhead moves but there’s no sound | Check the receiving instrument, output MIDI channel, and strip volume. |
| Clicking a row doesn’t switch the playing section | Click its Play icon. If the row turns amber, the request is waiting for its beat or bar. |
| Instances switch at different times | Match their playback mode, trigger, meter, transition policy, and **Timing Offset**. |
| The automation graph plays but the sound stays the same | Verify that the receiving instrument responds to the lane’s MIDI controller. |

[Keys Assist guide index](../README.md#plug-in-guides)
