# Multitrack Playback development

Multitrack Playback is a twelve-pad, disk-streaming, latching AU instrument built with JUCE 8.0.12. It retains the original AU identifier `aumu Pd12 Cstm`.

## Build

Requires Xcode, CMake and Git. Clone the pinned JUCE submodule:

```sh
git clone --recurse-submodules https://github.com/sethjeffery/pad-player.git
cd pad-player
```

The complete source ZIP already includes JUCE, so no submodule download is needed when building from that archive. JUCE is pinned to 8.0.12, commit `29396c22c93392d6738e021b83196283d6e4d850`.

```sh
export SDKROOT="$(xcrun --sdk macosx --show-sdk-path)"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_SYSROOT="$SDKROOT" -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0
cmake --build build --config Release --target PadPlayer_AU PadPlayerTests -j 4
ctest --test-dir build --output-on-failure
```

AU output: `build/PadPlayer_artefacts/Release/AU/Multitrack Playback.component`.

The local build above is arm64. Public Keys Assist installers support Intel and Apple silicon, target macOS 11 or later, and are Developer ID signed and notarized. Test on each supported architecture and any macOS versions claimed as tested.

For the local optional standalone app: `cmake --build build --target PadPlayer_Standalone -j 4`.

## Keys Assist installer

Set `version` to the suite version you are packaging, then build all three universal Audio Units with the SDK from the selected Xcode:

```sh
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
export SDKROOT="$(xcrun --sdk macosx --show-sdk-path)"
cmake -S . -B build/universal -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_SYSROOT="$SDKROOT" \
  '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
cmake --build build/universal --target PadPlayer_AU PadPlayerV2_AU Arranger_AU -j 8
packaging/build-installer.sh build/universal "$version" "dist/Keys-Assist-$version-unsigned.pkg"
```

The package installs the Audio Units for the current macOS account. Quit MainStage before installing. The **Auto-Pad Generator Examples** checkbox is selected by default. With it selected, the installer copies the bundled concert to `~/Music/MainStage/` and reveals it in Finder. If a concert with that name is already there, the installer reveals the existing copy and preserves its contents. Clear the checkbox to install only the Audio Units.

For direct distribution, install **Developer ID Application** and **Developer ID Installer** certificates with their private keys in your login keychain. Set both signing identities to their full certificate names and run the packaging script again. The installer version in the examples is the suite's package version.

```sh
export DEVELOPER_ID_APPLICATION='Developer ID Application: NAME (TEAMID)'
export DEVELOPER_ID_INSTALLER='Developer ID Installer: NAME (TEAMID)'
pkg="dist/Keys-Assist-$version.pkg"
packaging/build-installer.sh build/universal "$version" "$pkg"
xcrun notarytool submit "$pkg" --keychain-profile keys-assist --wait
# Continue once Apple's submission status is Accepted.
xcrun stapler staple "$pkg"
xcrun stapler validate "$pkg"
pkgutil --check-signature "$pkg"
spctl --assess --type install --verbose "$pkg"
```

Before publishing, test the stapled package from a clean account with the checkbox selected and cleared. Open the example concert and play its patches in MainStage to verify that the required instruments and sounds are available. Publish the matching complete source and third-party notices alongside the package, as with the previous release.

## Publishing Keys Assist

Use this workflow for every public installer release.

1. Check `gh release list --repo sethjeffery/keys-assist`, remote tags, and any installer versions already distributed. Set `version` to the requested version or the next unused patch version. Build from a committed revision of `main` with its pinned JUCE submodule. Use an isolated checkout or archived source when the working tree has unrelated edits.
2. Follow [Keys Assist installer](#keys-assist-installer) to build all three universal Audio Units, run all CTest suites, and sign, notarize, staple, and verify the package. Use the existing `keys-assist` notarization keychain profile. If it needs setup, run `xcrun notarytool store-credentials keys-assist`. Record the installer and MainStage checks performed.
3. Archive complete corresponding source from that same revision, including the pinned JUCE tree, examples, build instructions, licences, and notices. Name the assets `Keys-Assist-$version.pkg`, `Keys-Assist-$version-source.zip`, and `Keys-Assist-$version-SHA256SUMS.txt`. Generate SHA-256 checksums after stapling.
4. Tag the built commit `v$version`, push it and the source to GitHub, and use `gh release create` with `--verify-tag --draft` to upload all three assets and release notes. Download the draft assets and check them against the local files. Publish with `gh release edit "v$version" --draft=false --latest` and verify the release and installer are public.
5. Update the download button in `website/index.html` and the version label and download link in `README.md` to `https://github.com/sethjeffery/keys-assist/releases/download/v$version/Keys-Assist-$version.pkg`. Update any stale release information in the README. Commit these updates and push `main` to deploy the production website through Vercel. GitHub Releases hosts the installer.
6. Verify that the [production website](https://keys-assist.vercel.app/) and [GitHub README](https://github.com/sethjeffery/keys-assist#readme) both link to the new installer. Follow the production download link and verify the file against the published checksum. A published GitHub release alone does not complete the workflow.

## Playing

1. Select a pad button, assign WAV, AIFF, FLAC or MP3, and wait for **Ready**. Repeat for the bank.
2. Click the **play icon**. While another pad plays, select an empty pad and assign a file: it will crossfade automatically when Ready. Selecting a loaded pad crossfades immediately.
3. MIDI note-ons **60–71** select C–B, on any channel. MainStage's octave labels may differ; use MIDI note numbers. Note-offs do not stop the latched pad. MIDI selection respects the event's sample offset.
4. The lit **stop icon** fades to silence when clicked. MIDI CC120 (All Sound Off) immediately silences playback.
5. Crossfade, master fade and volume are host parameters and saved with the patch. Set either fade to 0 s for an immediate change.

Newly selected pads start at the beginning; reselecting the active pad leaves it running. A still-fading pad resumes at its current position. Rapid changes preserve every outgoing tail. Equal-power transitions with eased starts and ends, plus fixed −10.8 dB headroom keep normalized material below full scale, including twelve overlapping tails. This makes a single pad quieter: set the channel strip level during rehearsal.

## MainStage controller assignments

PadPlayer exposes sixteen host parameters: the existing Crossfade, Master fade and Volume, plus **Start / Stop** and twelve **Pad C** through **Pad B** switches. Map each MainStage key button to the matching Pad parameter, and the transport button to Start / Stop.

A pad value of On selects that key; the selected key reports On and the other eleven report Off. Releasing a momentary pad button does not deselect it or stop playback. Clicking an already-selected pad leaves it selected. The key switches behave as a radio group. Start / Stop is a normal toggle: On fades in, Off fades out.

Selection/status updates from plug-in buttons, host controls and MIDI note-ons are synchronized, including when the plug-in editor is closed. The pad On/Off status represents the selected destination, including an empty pad waiting for assignment; the animated fills show each pad's actual sounding level, including outgoing tails. Hardware lamp feedback still depends on the controller and MainStage routing.

Saved concerts retain the selected key and controller parameters, but always restore with Start / Stop Off. Existing patches with only the original three parameters remain compatible. After installing this version, restart MainStage and rescan the plug-in if the new parameters are not listed.

## Loading and saved state

Files stream directly from disk through macOS/JUCE decoders; the original files are not modified and no full-file PCM cache is generated. Each pad preloads its first 131,072 source frames (about three seconds at 44.1 kHz) for immediate starts, plus four fixed 32,768-frame streaming pages. Audio buffers use at most about **2 MiB per pad / 24 MiB for twelve pads**, independently of recording length, plus decoder, thread and host overhead. Staged replacements temporarily retain buffers for the sounding bank too. There is no longer a decoded-file size/duration limit; supported source rates are 8–384 kHz.

Each sounding pad has a background worker that reads ahead, including outgoing crossfade tails. Its decoder/file handle closes after about 250 ms idle; fixed buffers remain available for retriggering. Starting playback rewinds the active recording to its first frame. Short recordings that fit in the opening buffer need no disk reads during playback. Mono duplicates to stereo; multichannel files use the first two channels. Nonfinite and out-of-range decoded samples are sanitized.

The audio callback consumes immutable opening samples and protected streaming pages using atomics; it performs no file I/O, locking, allocation or object destruction. Buffer recycling and bank reclamation happen outside the callback. If a disk page is late, that voice holds its position, fades to silence over 128 samples and fades back in when data arrives. Loading and read errors are available in the file button tooltip.

Assignments to silent pads apply during playback without resetting sounding pads. Selecting an empty pad leaves the current pad playing; once its file is Ready, the selected pad crossfades in automatically. Choosing another pad while loading takes precedence, so a completed import does not steal the selection. Replacing an assignment that is already sounding still waits for that voice to fade out or playback to stop; that pending bank also delays other assignments in the same snapshot. Loading failures leave the current pad playing; hover over the file button to inspect the error.

Each note button has a teal fill that follows the actual stereo peak level contributed by that pad, including the recording itself, master volume, crossfade, buffering attenuation and output headroom. There are no percentage labels. Meters capture peaks immediately and decay smoothly with a 100 ms release; the display spans −60 to 0 dBFS and refreshes at 30 Hz. The white outline marks the pad selected in the editor; unassigned, inactive pads have subdued borders and text. The file button shows the selected pad’s filename, or Assign audio when empty. Click it to assign or replace audio. The play/stop icon is lit while playback is on. These levels are measured inside PadPlayer, before MainStage channel-strip effects and faders.

Master fades use an S-curve that eases toward silence over the configured duration. Crossfades use eased sine/cosine curves, avoiding the steep tail of the previous square-root fade. Volume changes are smoothed over 20 ms.

Saved state contains paths and controls, not audio bytes. Restoration loads asynchronously and starts stopped; wait for Ready, select a pad, and play. Keep audio in a fixed local folder and back it up with the concert. Audio-device/sample-rate changes restart loop positions and fade back in if playing.

## Before live use

- Prefer loop-edited WAV/AIFF/FLAC at the MainStage session sample rate. MP3 delay/padding and mismatched loop endpoints can click. Playback uses linear interpolation for sample-rate conversion; preconvert files for best quality.
- Keep audio on a reliable local SSD; streaming requires files to remain available throughout playback. An opening buffer is not a guarantee against an unplugged or stalled drive.
- Reopen the saved concert and verify all twelve assignments, including after moving to the live machine.
- At the intended audio buffer size, rehearse rapid note changes, fades, CC120, patch changes and audio-device/sample-rate changes.
- Run a full-length set and check MainStage CPU, memory and output peaks with the actual bank and interface.
- Keep a known-good component and concert backup. This is a local development build, not a notarized distribution release.

Automated checks cover live C-to-empty-E assignment, repeated background imports during playback, pad level rendering, fade taper and exact silence, fixed buffer memory, page recycling, loop interpolation, stalled-worker recovery, underrun fades, idle decoder cleanup, editor lifecycle, decoding, source-rate conversion, mono output, MIDI offsets, rapid transitions, bounded output, stop, state restoration, missing files and rate/block changes. Apple AU validation and MainStage rehearsal are separate checks; passing processor tests alone does not establish live reliability.

To verify a real recording across twelve simultaneous crossfade voices as well as the regular regression tests (including a check that streaming produces zero underruns):

```sh
build/PadPlayerTests_artefacts/Release/PadPlayerTests "/absolute/path/to/pad.mp3"
```
