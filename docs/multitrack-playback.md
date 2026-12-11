# Multitrack Playback

Play a backing track once, repeat a drum loop, or crossfade between pad recordings. Each instance holds up to 12 audio files, one per key from C to B.

[Set up](#set-up-in-mainstage) · [Tracks and loops](#play-a-track-or-loop) · [Switch recordings](#switch-recordings-live) · [Map a controller](#map-a-controller) · [Troubleshoot](#troubleshoot)

![Multitrack Playback with the E pad selected, Loop enabled, and audio levels visible on C and E during a crossfade](multitrack-playback.png)

## Set up in MainStage

1. Quit MainStage and run the Keys Assist installer. Reopen your concert and add a **Software Instrument** channel strip.
2. In the **Instrument** slot, choose **AU Instruments → Keys Assist → Multitrack Playback → Stereo**. Open the plug-in editor.
3. Click **C**, then **Assign audio**. Choose a WAV, AIFF, FLAC, or MP3. The button shows the filename after you assign it. Hover over it for loading status.
4. Leave **Playback** on **Manual** and press the Play icon in the upper right. Press it again to stop. The next Play starts the current recording from the beginning.

## Play a track or loop

| Goal | Settings |
| --- | --- |
| Play a backing track once | Clear **Loop**. Playback ends at the end of the file. Set **Fade In** to **0 s** if the opening needs to play at full level immediately. |
| Repeat a drum loop | Leave **Loop** checked. Use a file trimmed to the intended loop length, with the first beat at the start. Set **Fade In** and **Crossfade** to **0 s** for immediate starts and switches. |
| Layer transitions between ambient pads | Leave **Loop** checked and set **Crossfade** long enough for the recordings to overlap smoothly. |
| Start and stop with MainStage | Set **Playback** to **Host Transport** and use MainStage’s transport. In this mode the plug-in’s Play button follows the host. |

**Loop** is on by default and applies to the instance. With **Crossfade** at **0 s**, the repeat uses the file’s full length, including any silence at either end. For tempo-critical loops, export a WAV, AIFF, or FLAC at the intended tempo and test it against your click.

## Switch recordings live

Assign a second recording to a different pad. While the first is playing, click the second pad to switch. The white outline shows the selected pad. The teal fills show each recording’s audio level, so both pads can light during a crossfade.

- **Crossfade** controls overlap when you switch pads or when a loop repeats. A 2 s loop crossfade blends the opening 2 seconds into the final 2 seconds, then continues from 2 seconds into the file. Each repeat is shortened by the overlap. **0 s** switches or wraps immediately.
- **Fade In** controls the level ramp when starting and stopping. **0 s** starts or stops immediately.

Fade and Crossfade use at most half the recording’s duration. When switching pads, the shorter recording sets that limit. Your dial settings carry over when you select a longer recording.
- **Volume** controls the plug-in output before the MainStage channel-strip fader.

Selecting an empty pad leaves the current recording playing. If you assign a file to that pad, it switches once the file is ready. To replace a file that is currently sounding, switch away or stop first.

## Map a controller

- **Keyboard notes:** turn on **Trigger via MIDI note**. Each note selects the matching C–B pad in any octave. Releasing the key leaves the pad selected.
- **MainStage screen controls:** in Edit mode, map a button to each **Pad C** through **Pad B** parameter you need. Map your playback button to **Start / Stop** and use **Manual** mode. The selected pad reports On for button feedback.

## Save and move a concert

The concert stores file paths and settings. Keep the audio together in a fixed local folder and copy that folder when moving the concert to another Mac. Reopen the concert and check your assignments before a set. Manual playback restores stopped.

## Troubleshoot

| Symptom | Check |
| --- | --- |
| Plug-in missing | Confirm you’re using the instrument slot. In MainStage’s **Plug-In Manager**, select **Multitrack Playback** and choose **Reset & Rescan Selection**. |
| Play is unavailable | Switch to **Manual**, or start MainStage’s transport if **Host Transport** is selected. |
| A recording stays silent | Hover over its filename for a load error, then check **Volume**, channel-strip mute, and the MainStage output. |
| A loop clicks or lands late against the beat | Check the file’s start and end, tempo, and any encoder padding. Compare against a lossless export trimmed to the exact loop. |
| A file is missing after reopening | Reassign it from its new location and save the concert again. |

[Keys Assist guide index](../README.md#plug-in-guides)
