// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#include "MultitrackPlaybackProcessor.h"
#include "MultitrackPlaybackEditor.h"
#include "../Shared/HostControls.h"
#include "../Shared/PitchClasses.h"
#include <cmath>


const char* MultitrackPlaybackProcessor::getPadParameterID(int key) {
    static constexpr const char* ids[] = {"pad_c", "pad_cs", "pad_d", "pad_eb", "pad_e", "pad_f",
        "pad_fs", "pad_g", "pad_ab", "pad_a", "pad_bb", "pad_b"};
    return key >= 0 && key < 12 ? ids[key] : "";
}

juce::AudioProcessorValueTreeState::ParameterLayout MultitrackPlaybackProcessor::createParameters() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"crossfade",1},"Crossfade (seconds)",juce::NormalisableRange<float>(0.f,15.f,0.1f),4.f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"fade",1},"Fade In (seconds)",juce::NormalisableRange<float>(0.f,15.f,0.1f),3.f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"volume",1},"Volume",juce::NormalisableRange<float>(0.f,1.f,0.001f),0.8f));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"play", 1}, "Start / Stop", false));
    for (int k = 0; k < 12; ++k)
        p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{getPadParameterID(k), 1},
            "Pad " + juce::String(keys_assist::pitchClassNames[k]), k == 0, juce::AudioParameterBoolAttributes{}.withMeta(true)));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"midiTrigger", 1}, "Trigger via MIDI note", false));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"playbackMode", 1}, "Playback mode", juce::StringArray{"Manual", "Host Transport"}, 1));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"loop", 2}, "Loop", true));
    return {p.begin(),p.end()};
}
MultitrackPlaybackProcessor::MultitrackPlaybackProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      Thread("Pad file loader"), parameters(*this, nullptr, "PARAMETERS", createParameters()) {
    for (auto& level : padLevels) level.store(0);
    formats.registerBasicFormats();
    bank = std::make_unique<Bank>();
    published.store(bank.get());
    parameters.addParameterListener("play", this);
    parameters.addParameterListener("playbackMode", this);
    for (int k = 0; k < 12; ++k) parameters.addParameterListener(getPadParameterID(k), this);
    startTimerHz(30);
    startThread();
}
MultitrackPlaybackProcessor::~MultitrackPlaybackProcessor() {
    stopTimer();
    parameters.removeParameterListener("play", this);
    parameters.removeParameterListener("playbackMode", this);
    for (int k = 0; k < 12; ++k) parameters.removeParameterListener(getPadParameterID(k), this);
    stopThread(-1);
}
void MultitrackPlaybackProcessor::requestKey(int key) {
    if (key < 0 || key >= 12) return;
    selectedPad.store(key);
    pendingKey.store(key);
    // Notify the pressed pad first so MainStage's parameter learning identifies it.
    auto* parameter = parameters.getParameter(getPadParameterID(key));
    keys_assist::sendParameterGesture(*parameter, 1.0f);
    syncControllerParameters();
}
void MultitrackPlaybackProcessor::setPlaying(bool shouldPlay) {
    if (isTransportMode()) return;
    auto* parameter = parameters.getParameter("play");
    const float value = shouldPlay ? 1.0f : 0.0f;
    parameter->beginChangeGesture();
    if ((parameter->getValue() >= 0.5f) == shouldPlay)
        playback.store(shouldPlay ? Playback::starting : Playback::stopped);
    else
        parameter->setValueNotifyingHost(value);
    parameter->endChangeGesture();
}
void MultitrackPlaybackProcessor::parameterChanged(const juce::String& id, float value) {
    if (const auto owner = feedbackThread.load(); owner != nullptr && owner == juce::Thread::getCurrentThreadId()) return;
    if (id == "playbackMode") { playback.store(Playback::stopped); return; }
    if (id == "play") { if (!isTransportMode()) playback.store(value >= 0.5f ? Playback::starting : Playback::stopped); return; }
    if (value < 0.5f) return; // Releasing a key button doesn't deselect the latched pad.
    for (int k = 0; k < 12; ++k)
        if (id == getPadParameterID(k)) { selectedPad.store(k); pendingKey.store(k); return; }
}
void MultitrackPlaybackProcessor::syncControllerParameters() {
    // Host/UI notifications stay on the message thread, including feedback for MIDI changes.
    const auto previousThread = feedbackThread.exchange(juce::Thread::getCurrentThreadId());
    auto* playParameter = parameters.getParameter("play");
    const float playValue = isPlaying() ? 1.0f : 0.0f;
    if (std::abs(playParameter->getValue() - playValue) > 0.5f) playParameter->setValueNotifyingHost(playValue);
    for (int k = 0; k < 12; ++k) {
        auto* parameter = parameters.getParameter(getPadParameterID(k));
        const float value = selectedPad.load() == k ? 1.0f : 0.0f;
        if (std::abs(parameter->getValue() - value) > 0.5f) {
            // MainStage needs a complete edit gesture to update mapped switch feedback.
            keys_assist::sendParameterGesture(*parameter, value);
        }
    }
    feedbackThread.store(previousThread);
}
bool MultitrackPlaybackProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    return layout.getMainInputChannelSet().isDisabled()
        && (layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            || layout.getMainOutputChannelSet() == juce::AudioChannelSet::mono());
}
void MultitrackPlaybackProcessor::prepareToPlay(double rate, int) {
    sampleRateHz = rate;
    for (auto& level : padLevels) level.store(0);
    voices.fill({});
    masterGain = 0; masterPosition = 0;
    smoothedVolume = parameters.getRawParameterValue("volume")->load();
    acquireBank();
    if (activeKey >= 0 && audioBank->samples[(size_t) activeKey]) voices[(size_t) activeKey].gain = 1;
    transitionPosition = transitionSamples;
}
void MultitrackPlaybackProcessor::releaseResources() {
    if (audioBank) for (auto& stream : audioBank->samples) if (stream) stream->setDemand(-1);
    audioBank = nullptr;
    hazard.store(nullptr);
    candidateHazard.store(nullptr);
    for (auto& level : padLevels) level.store(0);
}
void MultitrackPlaybackProcessor::acquireBank() {
    Bank* next;
    do { next = published.load(); candidateHazard.store(next); } while (next != published.load());
    if (audioBank != next) {
        if (audioBank && masterGain > 0) {
            for (int k = 0; k < 12; ++k) {
                // shortcut: changed sounding assignments defer the snapshot; use per-voice ownership for active-file replacement.
                if (voices[(size_t) k].gain > 0 && audioBank->samples[(size_t) k] != next->samples[(size_t) k]) {
                    candidateHazard.store(nullptr);
                    return;
                }
            }
        }
        for (int k = 0; k < 12; ++k) {
            const auto index = (size_t) k;
            if (!audioBank || audioBank->samples[index] != next->samples[index]) {
                if (audioBank && audioBank->samples[index]) audioBank->samples[index]->setDemand(-1);
                voices[index] = {};
                padLevels[index].store(0);
                if (activeKey == k) activeKey = -1;
            }
        }
        hazard.store(next);
        audioBank = next;
    }
    candidateHazard.store(nullptr);
}
bool MultitrackPlaybackProcessor::loadFile(int key, const juce::File& file) {
    if (key < 0 || key >= 12) return false;
    const juce::ScopedLock lock(fileLock);
    files[(size_t) key] = file;
    statuses[(size_t) key] = "Loading...";
    dirty[(size_t) key] = true;
    notify();
    return true;
}
juce::String MultitrackPlaybackProcessor::getFileName(int key) const {
    const juce::ScopedLock lock(fileLock);
    return key >= 0 && key < 12 ? files[(size_t) key].getFileName() : juce::String{};
}
juce::String MultitrackPlaybackProcessor::getLoadStatus(int key) const {
    const juce::ScopedLock lock(fileLock);
    return key >= 0 && key < 12 ? statuses[(size_t) key] : juce::String{};
}
void MultitrackPlaybackProcessor::run() {
    while (!threadShouldExit()) {
        for (int key = 0; key < 12 && !threadShouldExit(); ++key) {
            juce::File file;
            {
                const juce::ScopedLock lock(fileLock);
                if (!dirty[(size_t) key]) continue;
                dirty[(size_t) key] = false;
                file = files[(size_t) key];
            }
            std::shared_ptr<TrackStream> sample;
            juce::String status = "Unassigned";
            if (file.getFullPathName().isNotEmpty()) {
                auto reader = std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
                if (!reader) status = "Missing or unsupported file";
                else if (reader->lengthInSamples <= 0 || !std::isfinite(reader->sampleRate)
                         || reader->sampleRate < 8000 || reader->sampleRate > 384000 || reader->numChannels == 0)
                    status = "Empty file or unsupported sample rate (8 to 384 kHz)";
                else try {
                    sample = std::make_shared<TrackStream>(file, std::move(reader));
                    status = "Ready";
                } catch (const std::bad_alloc&) {
                    status = "Not enough memory for streaming buffers";
                } catch (const std::exception&) {
                    status = "Could not decode opening audio";
                }
            }
            auto next = std::make_unique<Bank>(*bank);
            next->samples[(size_t) key] = std::move(sample);
            {
                const juce::ScopedLock lock(fileLock);
                if (dirty[(size_t) key]) continue;
                // Publish the decoded file and its status together with respect to a new assignment.
                retired.push_back(std::move(bank));
                bank = std::move(next);
                published.store(bank.get());
                statuses[(size_t) key] = status;
            }
        }
        {
            const juce::ScopedLock lock(fileLock);
            for (int k = 0; k < 12; ++k)
                if (!dirty[(size_t) k] && bank->samples[(size_t) k] && bank->samples[(size_t) k]->hasReadError())
                    statuses[(size_t) k] = "Disk read failed: check the audio file/drive";
        }
        // Read the temporary hazard first so promotion into the main hazard cannot be missed.
        const auto* candidate = candidateHazard.load();
        const auto* inUse = hazard.load();
        retired.erase(std::remove_if(retired.begin(), retired.end(),
            [inUse, candidate](const auto& item) { return item.get() != inUse && item.get() != candidate; }), retired.end());
        wait(20);
    }
}
void MultitrackPlaybackProcessor::rewindVoice(int key) {
    const auto index = (size_t) key;
    auto& voice = voices[index];
    voice.phase = 0;
    voice.overlap = 0;
    voice.streamGain = 1;
    voice.buffering = false;
    voice.lastFrame = {};
    audioBank->samples[index]->setDemand(0);
}
void MultitrackPlaybackProcessor::beginTransition(int key) {
    if (key < 0 || key >= 12) return;
    desiredKey = key;
    selectedPad.store(key);
    if (!audioBank || !audioBank->samples[(size_t) key] || key == activeKey) return;
    // Existing tails keep their positions and gains when another key arrives.
    const auto& sample = audioBank->samples[(size_t) key];
    const auto& voice = voices[(size_t) key];
    if (voice.gain <= 0 || voice.phase >= sample->getLength() * sampleRateHz)
        rewindVoice(key);
    double seconds = parameters.getRawParameterValue("crossfade")->load();
    seconds = std::min(seconds, 0.5 * sample->getLength() / sample->getSampleRate());
    for (size_t i = 0; i < voices.size(); ++i) {
        auto& item = voices[i];
        item.transitionGain = item.gain;
        if (item.gain > 0 && audioBank->samples[i]) {
            const auto& tail = *audioBank->samples[i];
            seconds = std::min(seconds, 0.5 * tail.getLength() / tail.getSampleRate());
        }
    }
    activeKey = key;
    transitionPosition = 0;
    transitionSamples = juce::jmax(1, (int) (sampleRateHz * seconds));
}
void MultitrackPlaybackProcessor::processBlock(juce::AudioBuffer<float>& output, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const bool transportMode = isTransportMode();
    const bool loop = parameters.getRawParameterValue("loop")->load() >= 0.5f;
    if (transportMode) {
        const auto position = keys_assist::hostPosition(*this);
        if (!position || !position->getIsPlaying()) playback.store(Playback::stopped);
        else if (!isPlaying()) playback.store(Playback::starting);
    }
    const bool midiTrigger = parameters.getRawParameterValue("midiTrigger")->load() >= 0.5f;
    acquireBank();
    const int key = pendingKey.exchange(-1);
    if (key >= 0) beginTransition(key);
    else if (desiredKey >= 0) beginTransition(desiredKey);
    output.clear();
    std::array<float, 12> peaks {};
    const auto updateDemand = [this, loop](int k, bool sounding) {
        if (auto* stream = audioBank->samples[(size_t) k].get()) {
            const auto& voice = voices[(size_t) k];
            const auto frame = (juce::int64) (voice.phase / sampleRateHz);
            const auto head = sounding && loop && voice.overlap > TrackStream::openingFrames * sampleRateHz
                ? (juce::int64) ((voice.phase + voice.overlap) / sampleRateHz - stream->getLength()) : -1;
            stream->setDemand(sounding && frame < stream->getLength() ? frame : -1, head);
        }
    };
    for (int k = 0; k < 12; ++k)
        updateDemand(k, (isPlaying() || masterPosition > 0) && (voices[(size_t) k].gain > 0 || activeKey == k));
    auto event = midi.cbegin();
    const float volumeTarget = parameters.getRawParameterValue("volume")->load();
    const float volumeStep = 1.0f / (float) juce::jmax(1.0, sampleRateHz * 0.02);
    const double fadeSeconds = parameters.getRawParameterValue("fade")->load();
    const double crossfadeSeconds = parameters.getRawParameterValue("crossfade")->load();
    std::array<double, 12> loopOverlaps {};
    if (loop)
        for (size_t k = 0; k < loopOverlaps.size(); ++k)
            if (const auto& sample = audioBank->samples[k])
                loopOverlaps[k] = std::min(0.5 * sample->getLength(),
                    std::round(crossfadeSeconds * sample->getSampleRate())) * sampleRateHz;
    int fadeKey = -2;
    float step = 1;
    for (int i = 0; i < output.getNumSamples(); ++i) {
        while (event != midi.cend() && (*event).samplePosition <= i) {
            const auto metadata = *event;
            if (metadata.numBytes == 3) {
                const auto* data = metadata.data;
                if (midiTrigger && (data[0] & 0xf0) == 0x90 && data[2] != 0) beginTransition((int) data[1] % 12);
                if ((data[0] & 0xf0) == 0xb0 && data[1] == 120) { masterGain = 0; masterPosition = 0; playback.store(Playback::stopped); }
            }
            ++event;
        }
        auto state = playback.load();
        if (state == Playback::starting && playback.compare_exchange_strong(state, Playback::running)) {
            if (activeKey >= 0) rewindVoice(activeKey);
            masterPosition = 0;
        }
        if (activeKey != fadeKey) {
            fadeKey = activeKey;
            const auto* sample = activeKey >= 0 ? audioBank->samples[(size_t) activeKey].get() : nullptr;
            const double seconds = sample
                ? std::min(fadeSeconds, 0.5 * sample->getLength() / sample->getSampleRate()) : fadeSeconds;
            step = 1.0f / (float) juce::jmax(1.0, sampleRateHz * seconds);
        }
        const float destination = state == Playback::stopped ? 0.0f : 1.0f;
        masterPosition += juce::jlimit(-step, step, destination - masterPosition);
        smoothedVolume += juce::jlimit(-volumeStep, volumeStep, volumeTarget - smoothedVolume);
        masterGain = masterPosition * masterPosition * (3 - 2 * masterPosition) * smoothedVolume;
        if (activeKey >= 0 && transitionPosition < transitionSamples) {
            const bool finished = ++transitionPosition == transitionSamples;
            const float t = (float) transitionPosition / (float) transitionSamples;
            const float eased = t * t * (3 - 2 * t);
            const float outgoing = finished ? 0 : std::cos(eased * juce::MathConstants<float>::halfPi);
            const float incoming = finished ? 1 : std::sin(eased * juce::MathConstants<float>::halfPi);
            for (int k = 0; k < 12; ++k) {
                auto& voice = voices[(size_t) k];
                const float tail = voice.transitionGain * outgoing;
                voice.gain = k == activeKey ? std::sqrt(tail * tail + incoming * incoming) : tail;
            }
        }
        if (masterPosition <= 0) continue;
        for (int k = 0; k < 12; ++k) {
            auto* sample = audioBank->samples[(size_t) k].get();
            auto& voice = voices[(size_t) k];
            if (!sample || voice.gain <= 0) continue;
            auto& phase = voice.phase;
            const auto end = sample->getLength() * sampleRateHz;
            if (phase >= end) continue;
            if (!loop) voice.overlap = 0;
            const auto overlap = loopOverlaps[(size_t) k];
            if (loop && voice.overlap <= 0 && phase >= end - overlap)
                voice.overlap = overlap;

            const auto index = (juce::int64) (phase / sampleRateHz);
            const bool wrapInterpolation = loop && voice.overlap <= 0;
            const float fraction = !wrapInterpolation && index == sample->getLength() - 1
                ? 0.0f : (float) ((phase - index * sampleRateHz) / sampleRateHz);
            float frame[2] {};
            bool ready = sample->readFrame(index, fraction, frame);
            if (ready && voice.overlap > 0) {
                const auto head = phase - (end - voice.overlap);
                const auto headIndex = (juce::int64) (head / sampleRateHz);
                const auto headFraction = (float) ((head - headIndex * sampleRateHz) / sampleRateHz);
                float headFrame[2] {};
                ready = sample->readFrame(headIndex, headFraction, headFrame);
                const float mix = (float) (head / voice.overlap);
                for (int ch = 0; ch < 2; ++ch)
                    frame[ch] += mix * (headFrame[ch] - frame[ch]);
            }
            auto& streamGain = voice.streamGain;
            if (ready) {
                streamGain = juce::jmin(1.0f, streamGain + 1.0f / 128);
                voice.lastFrame = {frame[0], frame[1]};
                voice.buffering = false;
            } else {
                if (!voice.buffering) { underruns.fetch_add(1); voice.buffering = true; }
                streamGain = juce::jmax(0.0f, streamGain - 1.0f / 128);
                frame[0] = voice.lastFrame[0]; frame[1] = voice.lastFrame[1];
            }
            for (int ch = 0; ch < output.getNumChannels(); ++ch) {
                const float value = frame[juce::jmin(ch, 1)] * voice.gain * masterGain * streamGain / std::sqrt(12.0f);
                output.addSample(ch, i, value);
                peaks[(size_t) k] = juce::jmax(peaks[(size_t) k], std::abs(value));
            }
            if (ready) {
                // Whole-Hz rates advance in integer steps, so fractional frame error cannot move the wrap.
                phase += sample->getSampleRate();
                if (phase >= end) {
                    if (loop) {
                        // The overlapping opening has already played, so continue from its end.
                        const auto skipped = voice.overlap > 0 ? voice.overlap : overlap;
                        phase = skipped + std::fmod(phase - end, end - skipped);
                        voice.overlap = 0;
                    } else if (k == activeKey && !transportMode) {
                        auto running = Playback::running;
                        playback.compare_exchange_strong(running, Playback::stopped);
                    }
                }
            } else {
                updateDemand(k, true);
            }
        }
    }
    // Capture short peaks between UI ticks, then release smoothly over 100 ms.
    const float meterRelease = (float) std::exp(-output.getNumSamples() / (sampleRateHz * 0.1));
    for (int k = 0; k < 12; ++k) {
        const float level = masterGain > 0 && voices[(size_t) k].gain > 0
            ? juce::jmax(peaks[(size_t) k], padLevels[(size_t) k].load() * meterRelease) : 0;
        padLevels[(size_t) k].store(level);
        updateDemand(k, masterPosition > 0 && voices[(size_t) k].gain > 0);
    }
    midi.clear();
}
juce::AudioProcessorEditor* MultitrackPlaybackProcessor::createEditor(){return new MultitrackPlaybackEditor(*this);}
void MultitrackPlaybackProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto xml=std::make_unique<juce::XmlElement>("PadPlayer");
    xml->setAttribute("selectedKey", selectedPad.load());
    const juce::ScopedLock lock(fileLock);
    for(int k=0;k<12;++k) xml->setAttribute("file"+juce::String(k),files[(size_t)k].getFullPathName());
    xml->addChildElement(parameters.copyState().createXml().release());
    copyXmlToBinary(*xml,dest);
}
void MultitrackPlaybackProcessor::setStateInformation(const void* data,int size) {
    auto xml=getXmlFromBinary(data,size);
    if(!xml||!xml->hasTagName("PadPlayer"))return;
    auto* parameterXml = xml->getChildByName("PARAMETERS");
    if (parameterXml == nullptr) return;
    auto state = juce::ValueTree::fromXml(*parameterXml);
    auto play = state.getChildWithProperty("id", "play");
    if (!play.isValid()) return;

    play.setProperty("value", 0, nullptr); // Restoring a concert never starts manual playback.
    const int selected = juce::jlimit(0, 11, xml->getIntAttribute("selectedKey", 0));
    for (int k = 0; k < 12; ++k) {
        if (auto key = state.getChildWithProperty("id", getPadParameterID(k)); key.isValid())
            key.setProperty("value", k == selected ? 1 : 0, nullptr);
        loadFile(k, juce::File(xml->getStringAttribute("file" + juce::String(k))));
    }
    parameters.replaceState(state);
    playback.store(Playback::stopped);
    selectedPad.store(selected);
    pendingKey.store(selected);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MultitrackPlaybackProcessor(); }
