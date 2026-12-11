# Modulator

Add **Modulator** as a MIDI FX on a MainStage software instrument strip. It passes your notes to the instrument and sends MIDI CC to shape parameters such as modulation, expression, and filter cutoff. The instrument must respond to the CC you choose.

## Add a modulator

Open **Modulation**. New instances start with a Random modulator on **CC 1 (Mod Wheel)**. Use **+** to add a controller, or select a row and use **Remove**. Click the CC name to change the controller. Choose **Random**, **LFO**, or **Envelope** using the buttons at the top.

| Type | Controls |
| --- | --- |
| Random | Choose the base Value, Wait, and Glide. Hover over or focus a dial, then drag its outer handle in either direction to set variation. The white slider shows the latest CC value. |
| LFO | Choose a waveform, cycle length, and value range. **Sync** sets the length in beats. **Phase** shifts the waveform within the cycle, and **Invert** flips it within the value range. |
| Envelope | Click to add a point, drag to move it, and press Delete or right-click to remove it. Set the length from ¼ to four bars. The ruler follows the host time signature. |

An LFO or envelope can start with playback, restart on **Every note**, or trigger on **First note** when the number of held notes goes from zero to one. The moving line shows the oscillator or envelope position. Turn on **Loop** to repeat the envelope after it triggers.

## Set playback and routing

Use the **Global** tab to choose host transport or manual playback, set the output MIDI channel, and control incoming CC pass-through. **Random Tempo Sync** gives Wait and Glide a fixed musical division at the host tempo. Turn it off to use their stored variation again. **Fade In** ramps CC11 from zero on each start. If the transport stops during the fade, Modulator holds the last expression value until playback restarts.

Click **?** for help on either tab.
