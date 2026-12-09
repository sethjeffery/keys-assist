# Modulator

Add **Modulator** as a MIDI FX on a MainStage software instrument strip. It passes your notes to the instrument and sends MIDI CC to shape parameters such as modulation, expression, and filter cutoff. The instrument must respond to the CC you choose.

## Add a modulator

Open **Modulation**. New instances start with a Random modulator on **CC 1 (Mod Wheel)**. Use **+** to add a controller, or select a row and use **Remove**. Click the CC name to change the controller. **Current** shows the latest value sent.

| Type | Controls |
| --- | --- |
| Random | Choose the value range, how long to wait between targets, and how slowly to glide toward them. |
| LFO | Choose a waveform, cycle length, and value range. **Sync** sets the length in beats. **Phase** shifts the waveform within the cycle, and **Invert** flips it within the value range. |
| Envelope | Click to add a point, drag to move it, and press Delete or right-click to remove it. Set the length from ¼ to four bars. The ruler follows the host time signature. |

An envelope can start with playback, restart on **Every note**, or trigger on **First note** when the number of held notes goes from zero to one. Turn on **Loop** to repeat the envelope after it triggers.

## Set playback and routing

Use the **Global** tab to choose host transport or manual playback, set the output MIDI channel, and control incoming CC pass-through. **Random Tempo Sync** applies to the Random wait and glide controls. **Fade In** ramps CC11 from zero on each start. If the transport stops during the fade, Modulator holds the last expression value until playback restarts.

Click **?** for help on either tab.
