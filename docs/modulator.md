# Modulator

Add **Modulator** as a MIDI FX on a MainStage software instrument strip. It passes your notes to the instrument and sends MIDI CC to shape parameters such as modulation, expression, and filter cutoff. The instrument must respond to the CC you choose.

## Add a modulator

Open **Modulation**. New instances start with a Random modulator on **CC 1 (Mod Wheel)**. Use **+** to add a controller, or select a row and use **Remove**. Click the CC name to change the controller. Choose **Random**, **LFO**, or **Envelope** using the buttons at the top.

| Type | Controls |
| --- | --- |
| Random | Choose the base Value, Wait, and Glide. Hover over or focus a dial, then drag its outer handle in either direction to set variation. The white slider shows the latest CC value. Each Random modulator has its own **Sync** checkbox for fixed Wait and Glide divisions at the host tempo. |
| LFO | Choose a waveform and cycle length. Drag the white dot vertically to set the base, and the blue dot vertically to set the range. Drag either dot horizontally to shift phase. Moving the blue dot below the base inverts the waveform. Phase snaps to zero near the horizontal centre. **Sync** sets the length in beats. |
| Envelope | Click to add a point, drag to move it, and press Delete or right-click to remove it. Set the length from ¼ to four bars. The ruler follows the host time signature. |

An LFO or envelope defaults to **First note**, which triggers when the number of held notes goes from zero to one. Choose **Every note** to retrigger on each note-on, or **Start** to retrigger when the host transport starts. Once triggered, modulation continues through transport stops. The moving line shows the oscillator or envelope position. Turn on **Loop** to repeat the envelope after it triggers.

## Set playback and routing

Use the **Global** tab to set the output MIDI channel and control incoming CC pass-through. Random modulators run whenever the host processes the plug-in. For a fade-in, configure a CC11 envelope with an upward ramp and **Loop** off, and select the trigger you want.

Click **?** for help on either tab.
