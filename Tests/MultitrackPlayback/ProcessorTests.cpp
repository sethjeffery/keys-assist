// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#include "MultitrackPlaybackProcessor.h"
#include "MultitrackPlaybackEditor.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

static void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}
static void waitForLoad(MultitrackPlaybackProcessor& p, int key, int attempts = 500) {
    for (int i = 0; i < attempts; ++i) {
        if (p.getLoadStatus(key) != "Loading...") return;
        juce::Thread::sleep(10);
    }
    throw std::runtime_error("loader timeout");
}
int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    try {
        auto file = juce::File("/private/tmp")
            .getNonexistentChildFile("pad-test", ".wav");
        struct Cleanup { juce::File file; ~Cleanup() { file.deleteFile(); } } cleanup {file};
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
        check(stream != nullptr, "temporary output stream");
        auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions{}
            .withSampleRate(24000).withNumChannels(1).withBitsPerSample(16));
        check(writer != nullptr, "WAV writer");
        juce::AudioBuffer<float> fixture(1, 2400);
        for (int i = 0; i < fixture.getNumSamples(); ++i) fixture.setSample(0, i, 0.5f);
        check(writer->writeFromAudioSampleBuffer(fixture, 0, fixture.getNumSamples()), "WAV write");
        writer.reset();
        MultitrackPlaybackProcessor p;
        check(p.isTransportMode(), "Host Transport must be the default");
        for (int attempt = 0; attempt < 3; ++attempt) {
            std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
            check(editor != nullptr, "editor missing");
            editor->setSize(900, 400);
            editor->setSize(760, 310);
            auto* loop = dynamic_cast<juce::ToggleButton*>(editor->findChildWithID("loop"));
            check(loop && loop->getToggleState(), "Loop checkbox is missing or unchecked by default");
            loop->setToggleState(false, juce::sendNotificationSync);
            check(p.parameters.getParameter("loop")->getValue() == 0, "Loop checkbox did not disable looping");
            loop->setToggleState(true, juce::sendNotificationSync);
            for (int i = 0; i < editor->getNumChildComponents(); ++i)
                check(!editor->getChildComponent(i)->getBounds().isEmpty(), "editor control has no bounds");
            auto* assign = editor->findChildWithID("assignAudio");
            auto* play = editor->findChildWithID("playStop");
            auto* help = dynamic_cast<juce::Button*>(editor->findChildWithID("help"));
            check(assign && assign->isVisible() && play && help, "header or file assignment control missing");
            help->setToggleState(true, juce::sendNotificationSync);
            check(!assign->isVisible() && play->isVisible(), "help did not replace the controls");
            for (auto* child : editor->getChildren())
                if (auto* documentation = dynamic_cast<HelpPanel*>(child)) {
                    check(documentation->isVisible(), "help is hidden");
                    for (auto* label : documentation->getChildren())
                        check(documentation->getLocalBounds().contains(label->getBounds()), "help text is clipped");
                }
            help->setToggleState(false, juce::sendNotificationSync);
            check(assign->isVisible(), "closing help did not restore the controls");
        }
        {
            struct Host : juce::AudioPlayHead {
                bool running = false, available = true;
                juce::Optional<PositionInfo> getPosition() const override {
                    if (!available) return {};
                    PositionInfo info; info.setIsPlaying(running); return info;
                }
            } host;
            MultitrackPlaybackProcessor controls;
            controls.prepareToPlay(48000, 128);
            juce::AudioBuffer<float> block(2, 128);
            juce::MidiBuffer notes;
            notes.addEvent(juce::MidiMessage::noteOn(1, 49, (juce::uint8) 100), 0);
            controls.processBlock(block, notes);
            check(controls.getSelectedKey() == 0, "MIDI triggering must default off");
            controls.parameters.getParameter("midiTrigger")->setValueNotifyingHost(1);
            for (int note = 0; note < 128; ++note) {
                notes.addEvent(juce::MidiMessage::noteOn(16, note, (juce::uint8) 100), 64);
                controls.processBlock(block, notes);
                check(controls.getSelectedKey() == note % 12, "octave-independent selection failed");
            }
            notes.addEvent(juce::MidiMessage::noteOff(1, 60), 0);
            notes.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 0), 0);
            controls.processBlock(block, notes);
            check(controls.getSelectedKey() == 7, "note release changed selection");
            controls.setPlayHead(&host);
            controls.parameters.getParameter("playbackMode")->setValueNotifyingHost(1);
            controls.processBlock(block, notes);
            check(!controls.isPlaying(), "stopped host started playback");
            host.running = true;
            controls.processBlock(block, notes);
            check(controls.isPlaying(), "host start ignored");
            controls.setPlaying(false);
            check(controls.isPlaying(), "manual control overrode transport");
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor(controls.createEditor());
                check(!editor->findChildWithID("playStop")->isEnabled(), "transport mode enables play button");
                auto* mode = dynamic_cast<juce::ComboBox*>(editor->findChildWithID("playbackMode"));
                mode->setSelectedId(1, juce::sendNotificationSync);
                check(editor->findChildWithID("playStop")->isEnabled(), "manual mode disables play button");
                mode->setSelectedId(2, juce::sendNotificationSync);
            }
            host.running = false;
            controls.processBlock(block, notes);
            check(!controls.isPlaying(), "host stop ignored");
            host.running = true; host.available = false;
            controls.processBlock(block, notes);
            check(!controls.isPlaying(), "missing position started playback");
            controls.setPlayHead(nullptr);
            controls.processBlock(block, notes);
            check(!controls.isPlaying(), "missing host started playback");
            juce::MemoryBlock state;
            controls.getStateInformation(state);
            MultitrackPlaybackProcessor restored;
            restored.setStateInformation(state.getData(), (int) state.getSize());
            check(restored.isTransportMode() && restored.parameters.getRawParameterValue("midiTrigger")->load() == 1,
                  "trigger and mode settings not restored");
            controls.releaseResources();
            std::cout << "PASS: optional MIDI, all octaves, host transport, mode controls and settings recall\n";
        }
        check(!p.loadFile(-1, file), "invalid key accepted");
        for (int k = 0; k < 12; ++k) { p.loadFile(k, file); waitForLoad(p, k); }
        check(p.getLoadStatus(0).startsWith("Ready"), "decode failed");
        p.prepareToPlay(48000, 128);
        juce::AudioBuffer<float> audio(2, 128);
        juce::MidiBuffer midi;
        p.parameters.getParameter("fade")->setValueNotifyingHost(0);
        p.parameters.getParameter("crossfade")->setValueNotifyingHost(0);
        p.parameters.getParameter("midiTrigger")->setValueNotifyingHost(1);
        p.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
        p.setPlaying(true);
        midi.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 64);
        p.processBlock(audio, midi);
        check(audio.getSample(0, 127) > 0, "no audio after MIDI");
        {
            MultitrackPlaybackProcessor timing;
            timing.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            timing.loadFile(4, file); waitForLoad(timing, 4);
            timing.prepareToPlay(48000, 128);
            timing.parameters.getParameter("fade")->setValueNotifyingHost(0);
            timing.parameters.getParameter("crossfade")->setValueNotifyingHost(0);
            timing.parameters.getParameter("midiTrigger")->setValueNotifyingHost(1);
            timing.setPlaying(true); // Default C is unassigned; E must wait for its MIDI offset.
            juce::AudioBuffer<float> timedAudio(2, 128);
            juce::MidiBuffer timedMidi;
            timedMidi.addEvent(juce::MidiMessage::noteOn(1, 64, (juce::uint8) 100), 64);
            timing.processBlock(timedAudio, timedMidi);
            for (int i = 0; i < 64; ++i) check(timedAudio.getSample(0, i) == 0, "MIDI offset ignored");
            check(timedAudio.getSample(0, 127) > 0, "no audio at MIDI offset");
            timing.releaseResources();
        }
        {
            auto loopFile = juce::File("/private/tmp").getNonexistentChildFile("pad-loop-test", ".wav");
            Cleanup loopCleanup {loopFile};
            std::unique_ptr<juce::OutputStream> loopOutput = loopFile.createOutputStream();
            auto loopWriter = format.createWriterFor(loopOutput, juce::AudioFormatWriterOptions{}
                .withSampleRate(24000).withNumChannels(1).withBitsPerSample(16));
            check(loopWriter != nullptr, "loop fixture writer");
            juce::AudioBuffer<float> pulse(1, 2400);
            pulse.clear();
            pulse.setSample(0, 0, 0.75f);
            pulse.setSample(0, 2399, 0.25f);
            check(loopWriter->writeFromAudioSampleBuffer(pulse, 0, 2400), "loop fixture write");
            loopWriter.reset();

            MultitrackPlaybackProcessor player;
            player.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            player.loadFile(0, loopFile); waitForLoad(player, 0);
            player.loadFile(4, file); waitForLoad(player, 4);
            constexpr int period = 4410; // 2400 source frames at 24 kHz, rendered at 44.1 kHz.
            constexpr int blockSize = 127;
            player.prepareToPlay(44100, blockSize);
            player.parameters.getParameter("fade")->setValueNotifyingHost(0);
            player.parameters.getParameter("crossfade")->setValueNotifyingHost(0);
            player.setPlaying(true);
            juce::AudioBuffer<float> block(2, blockSize);
            player.processBlock(block, midi);
            const auto outputScale = 0.8 / std::sqrt(12.0);
            const auto atStart = [&](double sourceSample) {
                return std::abs(block.getSample(0, 0) - sourceSample * outputScale) < 0.0001;
            };
            check(atStart(0.75), "zero Fade did not start at full level on the first sample");
            player.setPlaying(false);
            player.processBlock(block, midi);
            check(block.getMagnitude(0, blockSize) == 0, "zero Fade did not stop immediately");
            player.setPlaying(true);
            player.processBlock(block, midi);
            check(atStart(0.75), "manual Play resumed from the previous position");
            auto* play = player.parameters.getParameter("play");
            play->setValueNotifyingHost(0);
            play->setValueNotifyingHost(1);
            player.processBlock(block, midi);
            check(atStart(0.75), "host Start did not rewind after a quick stop and restart");
            player.requestKey(4);
            player.processBlock(block, midi);
            check(atStart(0.5), "zero Crossfade did not switch on the first sample");
            player.requestKey(0);
            for (int start = 0; start < 16 * period; start += blockSize) {
                player.processBlock(block, midi);
                for (int i = 0; i < blockSize && start + i < 16 * period; ++i) {
                    const auto phase = (start + i) % period;
                    const double source = phase * 24000.0 / 44100.0;
                    const double expected = source < 1 ? 0.75 * (1 - source)
                        : source >= 2399 ? 0.25 + 0.5 * (source - 2399)
                        : source > 2398 ? 0.25 * (source - 2398) : 0.0;
                    check(std::abs(block.getSample(0, i) - expected * outputScale) < 0.0001,
                          "resampled loop shifted or produced a gap at wrap");
                }
            }
            check(player.getUnderrunCount() == 0, "cached short loop underrun");

            player.parameters.getParameter("loop")->setValueNotifyingHost(0);
            player.prepareToPlay(44100, period + 4);
            block.setSize(2, period + 4);
            player.processBlock(block, midi);
            check(block.getSample(0, period - 1) > 0, "one-shot dropped the final source frame");
            check(block.getMagnitude(period, 4) == 0 && !player.isPlaying(), "one-shot did not stop at EOF");
            player.setPlaying(true);
            player.processBlock(block, midi);
            check(block.getSample(0, 0) > 0 && block.getMagnitude(period, 4) == 0,
                  "replaying a finished one-shot did not start at the beginning");

            juce::MemoryBlock oneShotState;
            player.getStateInformation(oneShotState);
            MultitrackPlaybackProcessor recalled;
            recalled.setStateInformation(oneShotState.getData(), (int) oneShotState.getSize());
            check(recalled.parameters.getParameter("loop")->getValue() == 0, "Loop setting was not restored");
            std::cout << "PASS: resampled loop boundaries, one-shot EOF and restart, and Loop recall\n";
        }
        {
            auto overlapFile = juce::File("/private/tmp").getNonexistentChildFile("pad-overlap-test", ".wav");
            Cleanup overlapCleanup {overlapFile};
            std::unique_ptr<juce::OutputStream> overlapOutput = overlapFile.createOutputStream();
            auto overlapWriter = format.createWriterFor(overlapOutput, juce::AudioFormatWriterOptions{}
                .withSampleRate(24000).withNumChannels(1).withBitsPerSample(16));
            check(overlapWriter != nullptr, "overlap fixture writer");
            juce::AudioBuffer<float> quarters(1, 9600);
            for (int i = 0; i < quarters.getNumSamples(); ++i)
                quarters.setSample(0, i, 0.1f + 0.2f * (i / 2400));
            check(overlapWriter->writeFromAudioSampleBuffer(quarters, 0, 9600), "overlap fixture write");
            overlapWriter.reset();

            MultitrackPlaybackProcessor player;
            player.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            player.loadFile(0, overlapFile); waitForLoad(player, 0);
            player.prepareToPlay(24000, 12001);
            player.parameters.getParameter("fade")->setValueNotifyingHost(0);
            auto* crossfade = player.parameters.getParameter("crossfade");
            auto* loop = player.parameters.getParameter("loop");
            juce::AudioBuffer<float> rendered(2, 12001);
            const auto matches = [&](int sample, double source) {
                return std::abs(rendered.getSample(0, sample) - source * 0.8 / std::sqrt(12.0)) < 0.0001;
            };
            crossfade->setValueNotifyingHost(crossfade->convertTo0to1(0.1f));
            player.setPlaying(true);
            player.processBlock(rendered, midi);
            check(matches(7200, 0.7) && matches(8400, 0.4) && matches(9600, 0.3),
                  "loop did not overlap the final tenth of a second with the opening");

            crossfade->setValueNotifyingHost(crossfade->convertTo0to1(2.0f));
            player.setPlaying(true);
            player.processBlock(rendered, midi);
            check(matches(4800, 0.5) && matches(7200, 0.5) && matches(9600, 0.5),
                  "loop crossfade exceeded half the recording");
            loop->setValueNotifyingHost(0);
            player.setPlaying(true);
            player.processBlock(rendered, midi);
            check(matches(8400, 0.7) && matches(9600, 0) && !player.isPlaying(),
                  "one-shot playback used the loop overlap");
            std::cout << "PASS: loop self-crossfade, half-length limit, and one-shot isolation\n";
        }
        float previous = audio.getSample(0, 127);
        for (int block = 0; block < 2500; ++block) {
            if (block % 7 == 0) midi.addEvent(juce::MidiMessage::noteOn(1, 60 + (block / 7) % 12, (juce::uint8) 100), 17);
            p.processBlock(audio, midi);
            for (int i = 0; i < 128; ++i) {
                const float value = audio.getSample(0, i);
                check(std::isfinite(value) && std::abs(value) <= 1.0f, "nonfinite/clipped output");
                check(std::abs(value - previous) < 0.02f, "rapid switch discontinuity");
                check(std::abs(value - audio.getSample(1, i)) < 0.00001f, "mono not duplicated");
                previous = value;
            }
        }
        juce::MemoryBlock state;
        p.getStateInformation(state);
        MultitrackPlaybackProcessor restored;
        restored.setStateInformation(state.getData(), (int) state.getSize());
        waitForLoad(restored, 11);
        check(!restored.isPlaying(), "restore auto-starts audio");
        check(restored.getFileName(0) == file.getFileName(), "path not restored");
        p.requestKey(0);
        for (int i = 0; i < 300; ++i) p.processBlock(audio, midi);
        const float sounding = audio.getSample(0, 127);
        p.loadFile(0, file.getSiblingFile("missing-pad-test.wav")); waitForLoad(p, 0);
        check(p.getLoadStatus(0).startsWith("Missing"), "missing file not reported");
        for (int i = 0; i < 20; ++i) p.processBlock(audio, midi);
        check(std::abs(audio.getSample(0, 127) - sounding) < 0.00001f, "import interrupted sounding bank");
        p.setPlaying(false);
        for (int i = 0; i < 100; ++i) p.processBlock(audio, midi);
        check(audio.getMagnitude(0, 128) == 0, "fade out not silent");
        p.processBlock(audio, midi);
        p.setPlaying(true);
        for (int i = 0; i < 100; ++i) p.processBlock(audio, midi);
        check(audio.getMagnitude(0, 128) == 0, "staged missing assignment not applied");
        p.requestKey(1);
        for (int i = 0; i < 300; ++i) p.processBlock(audio, midi);
        midi.addEvent(juce::MidiMessage::allSoundOff(1), 64);
        p.processBlock(audio, midi);
        check(audio.getSample(0, 63) > 0, "panic stopped before MIDI offset");
        for (int i = 64; i < 128; ++i) check(audio.getSample(0, i) == 0, "panic not immediate");
        p.prepareToPlay(96000, 1024);
        audio.setSize(2, 2048);
        p.processBlock(audio, midi);
        p.releaseResources();
        {
            MultitrackPlaybackProcessor live;
            live.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            live.loadFile(0, file); waitForLoad(live, 0);
            live.prepareToPlay(48000, 128);
            auto* fade = live.parameters.getParameter("fade");
            auto* crossfade = live.parameters.getParameter("crossfade");
            fade->setValueNotifyingHost(fade->convertTo0to1(0.1f));
            crossfade->setValueNotifyingHost(crossfade->convertTo0to1(0.5f));
            live.requestKey(0); live.setPlaying(true);
            audio.setSize(2, 128);
            for (int i = 0; i < 500; ++i) live.processBlock(audio, midi);
            check(live.getPadGainForTesting(0) > 0.79f, "C meter didn't show playback");
            live.requestKey(4);
            live.processBlock(audio, midi);
            check(live.getPadGainForTesting(0) > 0.79f && live.getPadGainForTesting(4) == 0, "selecting empty E interrupted C");
            live.loadFile(4, file); waitForLoad(live, 4);
            for (int i = 0; i < 9; ++i) live.processBlock(audio, midi);
            check(live.isPlaying(), "live assignment stopped playback");
            check(live.getPadGainForTesting(0) > 0.4f && live.getPadGainForTesting(0) < 0.7f
                  && live.getPadGainForTesting(4) > 0.4f && live.getPadGainForTesting(4) < 0.7f,
                  "loading selected E didn't crossfade automatically from C");
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor(live.createEditor());
                const auto* c = dynamic_cast<PadButton*>(editor->getChildComponent(0));
                auto* e = dynamic_cast<PadButton*>(editor->getChildComponent(4));
                if (e) e->onClick();
                check(c && e && std::abs(c->getPlaybackLevel() - live.getPadLevel(0)) < 0.001f
                      && std::abs(e->getPlaybackLevel() - live.getPadLevel(4)) < 0.001f,
                      "pad buttons didn't receive live levels");
                const auto* assignment = dynamic_cast<FileButton*>(editor->findChildWithID("assignAudio"));
                const auto* unused = dynamic_cast<PadButton*>(editor->getChildComponent(5));
                check(assignment && assignment->getButtonText() == file.getFileName(), "assignment button didn't show filename");
                check(c->hasAssignment() && e->hasAssignment() && unused && !unused->hasAssignment(), "unassigned pad styling state incorrect");
                auto image = editor->createComponentSnapshot(editor->getLocalBounds());
                juce::FileOutputStream png(juce::File("/private/tmp/padplayer-editor-preview.png"));
                check(png.openedOk() && png.setPosition(0) && png.truncate().wasOk() && juce::PNGImageFormat().writeImageToStream(image, png), "editor preview failed");
            }
            for (int i = 0; i < 8; ++i) live.processBlock(audio, midi);
            check(live.getPadGainForTesting(0) < 0.05f && live.getPadGainForTesting(0) > 0,
                  "outgoing fade didn't taper near silence");
            for (int i = 0; i < 3; ++i) live.processBlock(audio, midi);
            check(live.getPadGainForTesting(0) == 0 && live.getPadGainForTesting(4) > 0.79f, "crossfade didn't finish cleanly");
            const auto settledGain = live.getPadGainForTesting(4);
            live.processBlock(audio, midi);
            check(live.getPadGainForTesting(0) == 0 && live.getPadGainForTesting(4) == settledGain,
                  "completed crossfade changed the settled gains");
            live.requestKey(0);
            for (int i = 0; i < 200; ++i) live.processBlock(audio, midi);
            live.requestKey(4);
            for (int i = 0; i < 200; ++i) live.processBlock(audio, midi);
            check(live.getPadGainForTesting(0) == 0 && live.getPadGainForTesting(4) > 0.79f, "loaded E couldn't be reselected");
            for (int assignment = 0; assignment < 24; ++assignment) {
                live.loadFile(7, file);
                int retry = 0;
                do {
                    live.processBlock(audio, midi);
                    check(live.getPadGainForTesting(4) > 0.79f && live.getPadGainForTesting(7) == 0,
                          "background assignment stole selection or interrupted E");
                    juce::Thread::sleep(1);
                } while (live.getLoadStatus(7) == "Loading..." && ++retry < 500);
                check(retry < 500, "live assignment stress timeout");
            }
            live.processBlock(audio, midi);
            live.setPlaying(false);
            audio.setSize(2, 1);
            float previousLevel = live.getPadGainForTesting(4);
            float largestStep = 0;
            for (int i = 0; i < 2400; ++i) {
                live.processBlock(audio, midi);
                const auto level = live.getPadGainForTesting(4);
                check(level <= previousLevel && level >= 0, "master fade not monotonic");
                largestStep = juce::jmax(largestStep, previousLevel - level);
                if (i == 2159) check(level < 0.025f && level > 0, "master fade didn't taper toward silence");
                previousLevel = level;
            }
            live.processBlock(audio, midi);
            check(live.getPadGainForTesting(4) == 0 && largestStep < 0.0006f, "master fade ended abruptly or remained audible");
            live.releaseResources();
            check(live.getPadGainForTesting(0) == 0 && live.getPadGainForTesting(4) == 0, "meters weren't cleared on release");
            audio.setSize(2, 128);
            std::cout << "PASS: live C-to-empty-E assignment, reselection, curved fades, pad level rendering\n";
        }
        {
            auto meterFile = juce::File("/private/tmp").getNonexistentChildFile("pad-meter-test", ".wav");
            Cleanup meterCleanup {meterFile};
            std::unique_ptr<juce::OutputStream> meterOutput = meterFile.createOutputStream();
            auto meterWriter = format.createWriterFor(meterOutput, juce::AudioFormatWriterOptions{}
                .withSampleRate(48000).withNumChannels(2).withBitsPerSample(16));
            check(meterWriter != nullptr, "meter fixture writer");
            juce::AudioBuffer<float> signal(2, 48000);
            signal.clear();
            for (int i = 9600; i < 19200; ++i) {
                signal.setSample(0, i, 0.1f); signal.setSample(1, i, 0.05f);
            }
            for (int i = 19200; i < 28800; ++i) {
                signal.setSample(0, i, 0.2f); signal.setSample(1, i, 0.8f);
            }
            check(meterWriter->writeFromAudioSampleBuffer(signal, 0, 48000), "meter fixture write");
            meterWriter.reset();
            MultitrackPlaybackProcessor meter;
            meter.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            meter.loadFile(0, meterFile); waitForLoad(meter, 0);
            meter.prepareToPlay(48000, 480);
            meter.parameters.getParameter("fade")->setValueNotifyingHost(0);
            meter.parameters.getParameter("crossfade")->setValueNotifyingHost(0);
            meter.requestKey(0); meter.setPlaying(true);
            audio.setSize(2, 480);
            for (int i = 0; i < 100; ++i) meter.processBlock(audio, midi);
            for (int i = 0; i < 40; ++i) meter.processBlock(audio, midi);
            const float quiet = meter.getPadLevel(0);
            check(std::abs(quiet - audio.getMagnitude(0, 480)) < 0.00001f, "meter doesn't match quiet output audio");
            for (int i = 0; i < 20; ++i) meter.processBlock(audio, midi);
            const float loud = meter.getPadLevel(0);
            check(loud > quiet * 7.9f && loud < quiet * 8.1f, "meter doesn't follow recording dynamics");
            check(std::abs(loud - audio.getMagnitude(0, 480)) < 0.00001f, "meter missed the louder right channel");
            for (int i = 0; i < 40; ++i) meter.processBlock(audio, midi);
            check(meter.getPadLevel(0) < loud * 0.03f, "meter didn't decay during recorded silence");
            meter.parameters.getParameter("volume")->setValueNotifyingHost(0);
            for (int i = 0; i < 60; ++i) meter.processBlock(audio, midi);
            check(meter.getPadLevel(0) == 0 && audio.getMagnitude(0, 480) == 0, "muted pad still shows audio");
            check(meter.getPadLevel(1) == 0, "silent pad meter responds to another pad");
            meter.releaseResources();
            audio.setSize(2, 128);
            std::cout << "PASS: audio meters follow quiet/loud stereo content, recorded silence, volume and mute\n";
        }
        {
            MultitrackPlaybackProcessor controlled;
            controlled.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            check(controlled.getParameters().size() == 19, "host controls not exposed");
            for (int k : {0, 4, 9}) { controlled.loadFile(k, file); waitForLoad(controlled, k); }
            controlled.prepareToPlay(48000, 128);
            controlled.parameters.getParameter("fade")->setValueNotifyingHost(0);
            controlled.parameters.getParameter("crossfade")->setValueNotifyingHost(0);
            const auto hostPad = [&controlled](int key, bool on) {
                controlled.parameters.getParameter(MultitrackPlaybackProcessor::getPadParameterID(key))->setValueNotifyingHost(on ? 1.0f : 0.0f);
            };
            const auto checkFeedback = [&controlled](int selected, bool running) {
                controlled.syncControllerParametersForTesting();
                for (int k = 0; k < 12; ++k)
                    check((controlled.parameters.getParameter(MultitrackPlaybackProcessor::getPadParameterID(k))->getValue() > 0.5f) == (k == selected),
                          "controller pad feedback isn't one-hot");
                check((controlled.parameters.getParameter("play")->getValue() > 0.5f) == running, "transport feedback wrong");
            };
            audio.setSize(2, 128);
            controlled.parameters.getParameter("play")->setValueNotifyingHost(1);
            hostPad(7, true);
            checkFeedback(7, true);
            struct FeedbackListener : juce::AudioProcessorParameter::Listener {
                int begins = 0, ends = 0;
                bool offInsideGesture = false, editing = false;
                void parameterValueChanged(int, float value) override {
                    if (value == 0) offInsideGesture = editing;
                }
                void parameterGestureChanged(int, bool starting) override {
                    editing = starting;
                    if (starting) ++begins; else ++ends;
                }
            } feedback;
            auto* gParameter = controlled.parameters.getParameter(MultitrackPlaybackProcessor::getPadParameterID(7));
            gParameter->addListener(&feedback);
            hostPad(4, true);
            checkFeedback(4, true);
            gParameter->removeListener(&feedback);
            check(feedback.offInsideGesture && feedback.begins == 1 && feedback.ends == 1,
                  "G-to-E selection didn't send a complete Off feedback gesture");
            for (int i = 0; i < 250; ++i) controlled.processBlock(audio, midi);
            check(controlled.getSelectedKey() == 4 && controlled.getPadGainForTesting(4) > 0.79f,
                  "host pad control didn't select E");
            checkFeedback(4, true);
            hostPad(4, false);
            controlled.processBlock(audio, midi);
            check(controlled.getSelectedKey() == 4, "controller button release deselected E");
            checkFeedback(4, true);
            controlled.requestKey(0);
            for (int i = 0; i < 250; ++i) controlled.processBlock(audio, midi);
            checkFeedback(0, true);
            controlled.parameters.getParameter("midiTrigger")->setValueNotifyingHost(1);
            midi.addEvent(juce::MidiMessage::noteOn(1, 69, (juce::uint8) 100), 64);
            controlled.processBlock(audio, midi);
            for (int i = 0; i < 250; ++i) controlled.processBlock(audio, midi);
            check(controlled.getSelectedKey() == 9 && controlled.getPadGainForTesting(9) > 0.79f, "MIDI selection not reflected");
            checkFeedback(9, true);
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor(controlled.createEditor());
                const auto* selected = dynamic_cast<PadButton*>(editor->getChildComponent(9));
                const auto* assignment = dynamic_cast<FileButton*>(editor->findChildWithID("assignAudio"));
                auto* transport = dynamic_cast<PlaybackButton*>(editor->findChildWithID("playStop"));
                check(selected && selected->isSelected() && assignment && assignment->getButtonText() == file.getFileName(),
                      "editor didn't follow controller/MIDI selection");
                check(transport && transport->getToggleState(), "play icon didn't reflect transport state");
                transport->setToggleState(false, juce::dontSendNotification); transport->onClick();
                check(!controlled.isPlaying() && !transport->getToggleState(), "stop icon didn't switch playback off");
                transport->setToggleState(true, juce::dontSendNotification); transport->onClick();
                check(controlled.isPlaying() && transport->getToggleState(), "play icon didn't switch playback on");
            }
            controlled.parameters.getParameter("play")->setValueNotifyingHost(0);
            for (int i = 0; i < 100; ++i) controlled.processBlock(audio, midi);
            check(!controlled.isPlaying() && audio.getMagnitude(0, 128) == 0, "host stop didn't fade out");
            checkFeedback(9, false);
            controlled.setPlaying(true);
            for (int i = 0; i < 100; ++i) controlled.processBlock(audio, midi);
            checkFeedback(9, true);
            juce::MemoryBlock controllerState;
            controlled.getStateInformation(controllerState);
            MultitrackPlaybackProcessor recalled;
            recalled.setStateInformation(controllerState.getData(), (int) controllerState.getSize());
            check(!recalled.isPlaying() && recalled.parameters.getParameter("play")->getValue() == 0,
                  "controller state recall started playback");
            check(recalled.getSelectedKey() == 9 && recalled.parameters.getParameter("pad_a")->getValue() == 1,
                  "selected key/controller status not restored");
            midi.addEvent(juce::MidiMessage::allSoundOff(1), 64);
            controlled.processBlock(audio, midi);
            check(!controlled.isPlaying(), "controller panic didn't stop immediately");
            controlled.setPlaying(true);
            check(controlled.isPlaying(), "UI couldn't restart immediately after panic");
            midi.addEvent(juce::MidiMessage::allSoundOff(1), 0);
            controlled.processBlock(audio, midi);
            checkFeedback(9, false);
            controlled.releaseResources();
            std::cout << "PASS: host pad selection, one-hot feedback, button release, UI/MIDI sync, transport, panic and safe recall\n";
        }
        // Exercise paging, loop interpolation, worker stalls and idle handle cleanup.
        auto diskFile = juce::File("/private/tmp").getNonexistentChildFile("pad-stream-test", ".wav");
        Cleanup diskCleanup {diskFile};
        std::unique_ptr<juce::OutputStream> diskOutput = diskFile.createOutputStream();
        auto diskWriter = format.createWriterFor(diskOutput, juce::AudioFormatWriterOptions{}
            .withSampleRate(48000).withNumChannels(2).withBitsPerSample(16));
        check(diskWriter != nullptr, "stream fixture writer");
        juce::AudioBuffer<float> diskFixture(2, 400003);
        for (int i = 0; i < diskFixture.getNumSamples(); ++i) {
            diskFixture.setSample(0, i, 0.4f * std::sin((float) i * 0.01f));
            diskFixture.setSample(1, i, 0.3f * std::cos((float) i * 0.02f));
        }
        check(diskWriter->writeFromAudioSampleBuffer(diskFixture, 0, diskFixture.getNumSamples()), "stream fixture write");
        diskWriter.reset();
        juce::AudioFormatManager diskFormats;
        diskFormats.registerBasicFormats();
        TrackStream diskStream(diskFile, std::unique_ptr<juce::AudioFormatReader>(diskFormats.createReaderFor(diskFile)));
        check(diskStream.getBufferBytes() < 3 * 1024 * 1024, "stream memory isn't bounded");
        for (const juce::int64 position : {0LL, 131071LL, 131072LL, 200000LL, 399999LL, 400002LL, 150000LL}) {
            diskStream.setDemand(position);
            float frame[2] {};
            bool ready = false;
            for (int retry = 0; retry < 500 && !ready; ++retry) {
                ready = diskStream.readFrame(position, 0.5f, frame);
                if (!ready) juce::Thread::sleep(2);
            }
            check(ready, "stream page didn't become available");
            for (int ch = 0; ch < 2; ++ch) {
                const int next = ((int) position + 1) % diskFixture.getNumSamples();
                const float expected = 0.5f * (diskFixture.getSample(ch, (int) position) + diskFixture.getSample(ch, next));
                check(std::abs(frame[ch] - expected) < 0.0001f, "page or loop interpolation incorrect");
            }
        }
        diskStream.pauseWorker(true);
        juce::Thread::sleep(30);
        float stalled[2] {};
        check(!diskStream.readFrame(300000, 0, stalled), "stall fixture page was unexpectedly cached");
        diskStream.setDemand(300000);
        diskStream.pauseWorker(false);
        bool recovered = false;
        for (int retry = 0; retry < 500 && !recovered; ++retry) {
            recovered = diskStream.readFrame(300000, 0, stalled);
            if (!recovered) juce::Thread::sleep(2);
        }
        check(recovered, "disk stall didn't recover");
        diskStream.setDemand(-1);
        for (int retry = 0; retry < 500 && diskStream.isReaderOpen(); ++retry) juce::Thread::sleep(2);
        check(!diskStream.isReaderOpen(), "idle decoder wasn't released");
        check(!diskStream.hasReadError(), "stream reported a decode error");
        diskStream.setDemand(250000);
        bool reopened = false;
        for (int retry = 0; retry < 500 && !reopened; ++retry) {
            reopened = diskStream.readFrame(250000, 0, stalled);
            if (!reopened) juce::Thread::sleep(2);
        }
        check(reopened && diskStream.isReaderOpen(), "idle stream didn't reopen on demand");
        diskStream.setDemand(340000, 140000);
        bool bothPositionsReady = false;
        for (int retry = 0; retry < 500 && !bothPositionsReady; ++retry) {
            bothPositionsReady = diskStream.readFrame(340000, 0, stalled)
                && diskStream.readFrame(370000, 0, stalled)
                && diskStream.readFrame(140000, 0, stalled)
                && diskStream.readFrame(170000, 0, stalled);
            if (!bothPositionsReady) juce::Thread::sleep(2);
        }
        check(bothPositionsReady, "stream did not read ahead at both overlap positions");
        diskStream.setDemand(-1);
        {
            MultitrackPlaybackProcessor stalledPlayer;
            stalledPlayer.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            stalledPlayer.loadFile(0, diskFile); waitForLoad(stalledPlayer, 0);
            stalledPlayer.prepareToPlay(48000, 128);
            stalledPlayer.pauseStreamsForTesting(true);
            juce::Thread::sleep(30);
            stalledPlayer.parameters.getParameter("fade")->setValueNotifyingHost(0);
            stalledPlayer.parameters.getParameter("crossfade")->setValueNotifyingHost(0);
            stalledPlayer.requestKey(0); stalledPlayer.setPlaying(true);
            audio.setSize(2, 128);
            float last = 0;
            for (int block = 0; block < 1200; ++block) {
                stalledPlayer.processBlock(audio, midi);
                for (int i = 0; i < audio.getNumSamples(); ++i) {
                    const auto value = audio.getSample(0, i);
                    check(std::isfinite(value) && std::abs(value - last) < 0.02f, "underrun caused a discontinuity");
                    last = value;
                }
            }
            check(stalledPlayer.getUnderrunCount() == 1, "underrun not counted once per stall");
            check(audio.getMagnitude(0, 128) == 0, "stalled voice didn't fade to silence");
            stalledPlayer.pauseStreamsForTesting(false);
            juce::Thread::sleep(40);
            float recoveredPeak = 0;
            for (int block = 0; block < 100; ++block) {
                stalledPlayer.processBlock(audio, midi);
                recoveredPeak = juce::jmax(recoveredPeak, audio.getMagnitude(0, 128));
                juce::Thread::sleep(1);
            }
            check(recoveredPeak > 0.001f, "voice didn't recover after disk stall");
            stalledPlayer.releaseResources();
        }
        {
            auto hugeFile = juce::File("/private/tmp").getNonexistentChildFile("pad-huge-test", ".wav");
            Cleanup hugeCleanup {hugeFile};
            constexpr int hugeFrames = 70000000;
            auto out = hugeFile.createOutputStream();
            check(out != nullptr, "huge-file fixture stream");
            check(out->write("RIFF", 4) && out->writeInt(36 + hugeFrames * 2)
                  && out->write("WAVEfmt ", 8) && out->writeInt(16)
                  && out->writeShort(1) && out->writeShort(1) && out->writeInt(44100)
                  && out->writeInt(88200) && out->writeShort(2) && out->writeShort(16)
                  && out->write("data", 4) && out->writeInt(hugeFrames * 2)
                  && out->setPosition(44 + (juce::int64) hugeFrames * 2 - 1) && out->writeByte(0),
                  "huge sparse WAV fixture write");
            out.reset();
            MultitrackPlaybackProcessor hugePad;
            hugePad.loadFile(0, hugeFile); waitForLoad(hugePad, 0);
            check(hugePad.getLoadStatus(0).startsWith("Ready"), "old decoded-size limit still applies");
            hugePad.prepareToPlay(48000, 128);
            check(hugePad.getStreamBufferBytesForTesting() < 3 * 1024 * 1024, "huge recording allocated whole-file memory");
            hugePad.releaseResources();
        }
        if (argc == 2) {
            MultitrackPlaybackProcessor longPad;
            longPad.parameters.getParameter("playbackMode")->setValueNotifyingHost(0);
            for (int k = 0; k < 12; ++k) {
                longPad.loadFile(k, juce::File(argv[1])); waitForLoad(longPad, k, 12000);
                check(longPad.getLoadStatus(k).startsWith("Ready"), "long audio bank import failed");
            }
            std::cout << "Real-file import: " << longPad.getLoadStatus(0) << '\n';
            check(longPad.getLoadStatus(0).startsWith("Ready"), "long audio import failed");
            longPad.prepareToPlay(48000, 128);
            longPad.parameters.getParameter("fade")->setValueNotifyingHost(0);
            check(longPad.getStreamBufferBytesForTesting() < 25 * 1024 * 1024, "long-file bank exceeds buffer budget");
            std::cout << "12-pad audio buffers: " << longPad.getStreamBufferBytesForTesting() << " bytes\n";
            longPad.parameters.getParameter("crossfade")->setValueNotifyingHost(1);
            longPad.parameters.getParameter("midiTrigger")->setValueNotifyingHost(1);
            longPad.requestKey(0);
            longPad.setPlaying(true);
            float peak = 0;
            audio.setSize(2, 128);
            for (int block = 0; block < 2000; ++block) {
                if (block < 12) midi.addEvent(juce::MidiMessage::noteOn(1, 60 + block, (juce::uint8) 100), 0);
                longPad.processBlock(audio, midi);
                const float magnitude = audio.getMagnitude(0, audio.getNumSamples());
                check(std::isfinite(magnitude) && magnitude <= 1, "invalid long-pad output");
                peak = juce::jmax(peak, magnitude);
                juce::Thread::sleep(3);
            }
            check(peak > 0.00001f, "long pad produced no audio");
            check(longPad.getUnderrunCount() == 0, "long MP3 streaming underrun");
            std::cout << "12-voice MP3 streaming underruns: " << longPad.getUnderrunCount() << '\n';
            longPad.releaseResources();
            const juce::File sourceFile(argv[1]);
            auto reference = std::unique_ptr<juce::AudioFormatReader>(diskFormats.createReaderFor(sourceFile));
            TrackStream seekStream(sourceFile, std::unique_ptr<juce::AudioFormatReader>(diskFormats.createReaderFor(sourceFile)));
            for (const auto location : {seekStream.getLength() / 2, seekStream.getLength() - 1}) {
                seekStream.setDemand(location);
                float actual[2] {};
                bool available = false;
                for (int retry = 0; retry < 5000 && !available; ++retry) {
                    available = seekStream.readFrame(location, 0.5f, actual);
                    if (!available) juce::Thread::sleep(2);
                }
                check(available, "MP3 middle/end seek timed out");
                juce::AudioBuffer<float> expected(2, 2);
                check(reference->read(&expected, 0, 1, location, true, true), "MP3 reference frame failed");
                check(reference->read(&expected, 1, 1, (location + 1) % seekStream.getLength(), true, true), "MP3 loop reference failed");
                for (int ch = 0; ch < 2; ++ch)
                    check(std::abs(actual[ch] - 0.5f * (expected.getSample(ch, 0) + expected.getSample(ch, 1))) < 0.0001f,
                          "MP3 seek/loop sample mismatch");
            }
            seekStream.setDemand(-1);
            std::cout << "PASS: real MP3 seeks and loop-boundary interpolation\n";
        }
        std::cout << "PASS: editor lifecycle and controls, decoding, resampling, mono, MIDI offsets, rapid transitions, headroom, stop, restore, missing files, sample-rate/block changes\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
