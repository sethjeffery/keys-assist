# Keys Assist Developer Guide

Build, test, install, and publish the four Keys Assist Audio Units. For MainStage setup and workflows, see the [plug-in guides](../README.md#plug-in-guides).

[Build and test](#build-and-test) · [Install and validate](#install-and-validate) · [Publishing](#publishing-keys-assist) · [Implementation notes](#implementation-notes)

## Build and test

Use macOS, Xcode, CMake 3.22 or newer, and Git. The project pins JUCE 8.0.12 at `29396c22c93392d6738e021b83196283d6e4d850`. The complete source archive attached to a release includes that dependency.

```sh
git clone --recurse-submodules https://github.com/sethjeffery/keys-assist.git
cd keys-assist
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
export SDKROOT="$(xcrun --sdk macosx --show-sdk-path)"
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --target MultitrackPlayback_AU GenerativePad_AU Arranger_AU GenerativeModulation_AU \
  MultitrackPlaybackTests GenerativePadEngineTests GenerativePadProcessorTests GenerativeModulationTests ArrangerTests ArrangerEditingTests -j 8
ctest --test-dir build --output-on-failure
```

Run the editor tests from a macOS GUI session so JUCE can open menus. Build universal binaries for distribution as described in [Keys Assist installer](#keys-assist-installer). The deployment target is macOS 11. State which macOS and MainStage versions were actually tested.

## Install and validate

Quit MainStage before replacing a bundle. Find each component in `build/<target>_artefacts/Release/AU/`. For a local build, sign the complete bundle with `codesign --force --sign - <bundle>`, then copy it into `~/Library/Audio/Plug-Ins/Components/` with `ditto`. Reopen MainStage and rescan if needed.

| Product | CMake target | Audio Unit validation |
| --- | --- | --- |
| Multitrack Playback | `MultitrackPlayback_AU` | `auval -v aumu Pd12 Cstm` |
| Generative Pad | `GenerativePad_AU` | `auval -v aumi PdV2 PdPl` |
| Modulator | `GenerativeModulation_AU` | `auval -v aumi GnMd PdPl` |
| Arranger | `Arranger_AU` | `auval -v aumi Arng PdPl` |

For native MIDI FX integration checks, build the `GenerativePadAUProbe`, `GenerativeModulationAUProbe`, and `ArrangerAUProbe` targets. Pass each probe its corresponding built component. Also pass `build/ArrangerProbeState.bin` to the Arranger probe. CTest’s `ArrangerTests` writes that fixture. These probes exercise the AU wrapper’s MIDI output and transport callbacks. Test routing, patch changes, hardware mappings, and concert reopen separately in MainStage.

## Keys Assist installer

Set `version` to the suite version you are packaging, then build all four universal Audio Units with the SDK from the selected Xcode:

```sh
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer
export SDKROOT="$(xcrun --sdk macosx --show-sdk-path)"
cmake -S . -B build/universal -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_SYSROOT="$SDKROOT" \
  '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
cmake --build build/universal --target MultitrackPlayback_AU GenerativePad_AU Arranger_AU GenerativeModulation_AU -j 8
packaging/build-installer.sh build/universal "$version" "dist/Keys-Assist-$version-unsigned.pkg"
```

The package installs the Audio Units for the current macOS account. Quit MainStage before installing. The **Keys Assist Examples** checkbox is selected by default. With it selected, the installer copies the bundled concert to `~/Music/MainStage/` and reveals it in Finder. If a concert with that name is already there, the installer reveals the existing copy and preserves its contents. Clear the checkbox to install only the Audio Units.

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
2. Follow [Keys Assist installer](#keys-assist-installer) to build all four universal Audio Units, run all CTest suites, and sign, notarize, staple, and verify the package. Use the existing `keys-assist` notarization keychain profile. If it needs setup, run `xcrun notarytool store-credentials keys-assist`. Record the installer and MainStage checks performed.
3. Archive complete corresponding source from that same revision, including the pinned JUCE tree, examples, build instructions, licences, and notices. Name the assets `Keys-Assist-$version.pkg`, `Keys-Assist-$version-source.zip`, and `Keys-Assist-$version-SHA256SUMS.txt`. Generate SHA-256 checksums after stapling.
4. Tag the built commit `v$version`, push it and the source to GitHub, and use `gh release create` with `--verify-tag --draft` to upload all three assets and release notes. Download the draft assets and check them against the local files. Publish with `gh release edit "v$version" --draft=false --latest` and verify the release and installer are public.
5. Update the download button in `website/index.html` and the version label and download link in `README.md` to `https://github.com/sethjeffery/keys-assist/releases/download/v$version/Keys-Assist-$version.pkg`. Update any stale release information in the README. Commit these updates and push `main` to deploy the production website through Vercel. GitHub Releases hosts the installer.
6. Verify that the [production website](https://keys-assist.vercel.app/) and [GitHub README](https://github.com/sethjeffery/keys-assist#readme) both link to the new installer. Follow the production download link and verify the file against the published checksum. A published GitHub release alone does not complete the workflow.

## Implementation notes

| Plug-in | Source and behavior | Tests |
| --- | --- | --- |
| Multitrack Playback | `Source/MultitrackPlayback/MultitrackPlaybackProcessor.cpp` manages selection, fades, and rendering. `Source/MultitrackPlayback/TrackStream.cpp` preloads up to 131,072 source frames and reads ahead on a worker. A late page holds that voice’s position and ramps it briefly to silence until data arrives. Loop phase uses the source and host sample rates, with interpolation across the wrap. | `MultitrackPlaybackTests` covers resampling, loop and one-shot boundaries, fades, streaming stalls, and state. Pass an absolute recording path to the test executable to exercise a real file across 12 voices. |
| Generative Pad | `Source/GenerativePad/GenerativeEngine.h` owns scheduling, note ownership, and controller interpolation. The processor merges generated and incoming MIDI in event order. Held voice identity is limited by MIDI 1.0 pitch and channel. The engine is bounded, while JUCE buffer growth is possible with unusually dense traffic. Lifecycle events without a MIDI output callback rely on the host to release downstream voices when an instance is removed. | `GenerativePadEngineTests`, `GenerativePadProcessorTests`, and `GenerativePadAUProbe` cover scheduling, scales, pass-through, state, and native MIDI output. |
| Modulator | Shares Generative Pad’s Random curve and range controls. The processor publishes edits to a bank of MIDI controllers and renders Random, LFO, and Envelope data alongside incoming performance notes. | `GenerativeModulationTests` and `GenerativeModulationAUProbe` cover controller edits, envelope triggers, state migration, MIDI routing, fade-in, and native MIDI output. |
| Arranger | `Source/Arranger/Engine.h` schedules notes, sections, and CC on a 960 PPQ grid. `Source/Arranger/SongState.cpp` validates edits and handles saved state. The processor publishes edits through three fixed snapshots. Section transitions use the host meter and global bar or beat boundaries. Each section can store up to 256 notes and eight automation lanes of 128 nodes. | `ArrangerTests`, `ArrangerEditingTests`, and `ArrangerAUProbe` cover scheduling, state, concurrent edits, editor controls, and native MIDI output. |

Arranger builds with [a patch to the pinned JUCE AU wrapper](../cmake/ArrangerAudioUnit.patch) so hosts can read Current Section as a named index and refresh its names after edits. The build applies the patch to a generated copy of the wrapper.

For extra Arranger diagnostics, configure with `-DARRANGER_SANITIZERS=ON`, rebuild `ArrangerTests` and `ArrangerEditingTests`, and run `ctest --test-dir build -R '^Arranger' --output-on-failure`. Disable the setting and rebuild before packaging.

Keep the Generative Pad AU identity and version 12 state import compatible with the bundled MainStage concert.
