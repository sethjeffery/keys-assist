// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>


const char* PadPlayerProcessor::getPadParameterID(int key) {
    static constexpr const char* ids[] = {"pad_c", "pad_cs", "pad_d", "pad_eb", "pad_e", "pad_f",
        "pad_fs", "pad_g", "pad_ab", "pad_a", "pad_bb", "pad_b"};
    return key >= 0 && key < 12 ? ids[key] : "";
}

juce::AudioProcessorValueTreeState::ParameterLayout PadPlayerProcessor::createParameters() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"crossfade",1},"Crossfade (seconds)",juce::NormalisableRange<float>(0.f,15.f,0.1f),4.f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"fade",1},"Master fade (seconds)",juce::NormalisableRange<float>(0.f,15.f,0.1f),3.f));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(juce::ParameterID{"volume",1},"Volume",juce::NormalisableRange<float>(0.f,1.f,0.001f),0.8f));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"play", 1}, "Start / Stop", false));
    static constexpr const char* notes[] = {"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"};
    for (int k = 0; k < 12; ++k)
        p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{getPadParameterID(k), 1},
            "Pad " + juce::String(notes[k]), k == 0, juce::AudioParameterBoolAttributes{}.withMeta(true)));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"midiTrigger", 1}, "Trigger via MIDI note", false));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID{"playbackMode", 1}, "Playback mode", juce::StringArray{"Manual", "Transport"}, 0));
    p.push_back(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{"loop", 2}, "Loop", true));
    return {p.begin(),p.end()};
}
PadPlayerProcessor::PadPlayerProcessor()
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
PadPlayerProcessor::~PadPlayerProcessor() {
    stopTimer();
    parameters.removeParameterListener("play", this);
    parameters.removeParameterListener("playbackMode", this);
    for (int k = 0; k < 12; ++k) parameters.removeParameterListener(getPadParameterID(k), this);
    stopThread(-1);
}
void PadPlayerProcessor::requestKey(int key) {
    if (key < 0 || key >= 12) return;
    selectedPad.store(key);
    pendingKey.store(key);
    // Notify the pressed pad first so MainStage's parameter learning identifies it.
    auto* parameter = parameters.getParameter(getPadParameterID(key));
    parameter->beginChangeGesture();
    parameter->setValueNotifyingHost(1);
    parameter->endChangeGesture();
    syncControllerParameters();
}
void PadPlayerProcessor::setPlaying(bool shouldPlay) {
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
void PadPlayerProcessor::parameterChanged(const juce::String& id, float value) {
    if (const auto owner = feedbackThread.load(); owner != nullptr && owner == juce::Thread::getCurrentThreadId()) return;
    if (id == "playbackMode") { playback.store(Playback::stopped); return; }
    if (id == "play") { if (!isTransportMode()) playback.store(value >= 0.5f ? Playback::starting : Playback::stopped); return; }
    if (value < 0.5f) return; // Releasing a key button doesn't deselect the latched pad.
    for (int k = 0; k < 12; ++k)
        if (id == getPadParameterID(k)) { selectedPad.store(k); pendingKey.store(k); return; }
}
void PadPlayerProcessor::syncControllerParameters() {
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
            parameter->beginChangeGesture();
            parameter->setValueNotifyingHost(value);
            parameter->endChangeGesture();
        }
    }
    feedbackThread.store(previousThread);
}
bool PadPlayerProcessor::isBusesLayoutSupported(const BusesLayout& layout) const {
    return layout.getMainInputChannelSet().isDisabled()
        && (layout.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
            || layout.getMainOutputChannelSet() == juce::AudioChannelSet::mono());
}
void PadPlayerProcessor::prepareToPlay(double rate, int) {
    sampleRateHz = rate;
    for (auto& level : padLevels) level.store(0);
    phases.fill(0); gains.fill(0); startGains.fill(0);
    streamGains.fill(1); buffering.fill(false);
    masterGain = 0; masterPosition = 0;
    smoothedVolume = parameters.getRawParameterValue("volume")->load();
    acquireBank();
    if (activeKey >= 0 && audioBank->samples[(size_t) activeKey]) gains[(size_t) activeKey] = 1;
    startGains = gains;
    transitionPosition = transitionSamples;
}
void PadPlayerProcessor::releaseResources() {
    if (audioBank) for (auto& stream : audioBank->samples) if (stream) stream->setDemand(-1);
    audioBank = nullptr;
    hazard.store(nullptr);
    candidateHazard.store(nullptr);
    for (auto& level : padLevels) level.store(0);
}
void PadPlayerProcessor::acquireBank() {
    Bank* next;
    do { next = published.load(); candidateHazard.store(next); } while (next != published.load());
    if (audioBank != next) {
        if (audioBank && masterGain > 0) {
            for (int k = 0; k < 12; ++k) {
                // shortcut: changed sounding assignments defer the snapshot; use per-voice ownership for active-file replacement.
                if (gains[(size_t) k] > 0 && audioBank->samples[(size_t) k] != next->samples[(size_t) k]) {
                    candidateHazard.store(nullptr);
                    return;
                }
            }
        }
        for (int k = 0; k < 12; ++k) {
            const auto index = (size_t) k;
            if (!audioBank || audioBank->samples[index] != next->samples[index]) {
                if (audioBank && audioBank->samples[index]) audioBank->samples[index]->setDemand(-1);
                phases[index] = 0; gains[index] = 0; startGains[index] = 0;
                streamGains[index] = 1; buffering[index] = false;
                lastFrames[index].fill(0);
                padLevels[index].store(0);
                if (activeKey == k) activeKey = -1;
            }
        }
        hazard.store(next);
        audioBank = next;
    }
    candidateHazard.store(nullptr);
}
bool PadPlayerProcessor::loadFile(int key, const juce::File& file) {
    if (key < 0 || key >= 12) return false;
    const juce::ScopedLock lock(fileLock);
    files[(size_t) key] = file;
    statuses[(size_t) key] = "Loading...";
    dirty[(size_t) key] = true;
    notify();
    return true;
}
juce::String PadPlayerProcessor::getFileName(int key) const {
    const juce::ScopedLock lock(fileLock);
    return key >= 0 && key < 12 ? files[(size_t) key].getFileName() : juce::String{};
}
juce::String PadPlayerProcessor::getLoadStatus(int key) const {
    const juce::ScopedLock lock(fileLock);
    return key >= 0 && key < 12 ? statuses[(size_t) key] : juce::String{};
}
void PadPlayerProcessor::run() {
    while (!threadShouldExit()) {
        for (int key = 0; key < 12 && !threadShouldExit(); ++key) {
            juce::File file;
            {
                const juce::ScopedLock lock(fileLock);
                if (!dirty[(size_t) key]) continue;
                dirty[(size_t) key] = false;
                file = files[(size_t) key];
            }
            std::shared_ptr<PadStream> sample;
            juce::String status = "Unassigned";
            if (file.getFullPathName().isNotEmpty()) {
                auto reader = std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
                if (!reader) status = "Missing or unsupported file";
                else if (reader->lengthInSamples <= 0 || !std::isfinite(reader->sampleRate)
                         || reader->sampleRate < 8000 || reader->sampleRate > 384000 || reader->numChannels == 0)
                    status = "Empty file or unsupported sample rate (8–384 kHz)";
                else try {
                    sample = std::make_shared<PadStream>(file, std::move(reader));
                    status = "Ready";
                } catch (const std::bad_alloc&) {
                    status = "Not enough memory for streaming buffers";
                } catch (const std::exception&) {
                    status = "Could not decode opening audio";
                }
            }
            {
                const juce::ScopedLock lock(fileLock);
                if (dirty[(size_t) key]) continue;
            }
            auto next = std::make_unique<Bank>(*bank);
            next->samples[(size_t) key] = std::move(sample);
            retired.push_back(std::move(bank));
            bank = std::move(next);
            published.store(bank.get());
            {
                const juce::ScopedLock lock(fileLock);
                if (!dirty[(size_t) key]) statuses[(size_t) key] = status;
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
void PadPlayerProcessor::rewindVoice(int key) {
    const auto index = (size_t) key;
    phases[index] = 0;
    streamGains[index] = 1;
    buffering[index] = false;
    lastFrames[index].fill(0);
    audioBank->samples[index]->setDemand(0);
}
void PadPlayerProcessor::beginTransition(int key) {
    if (key < 0 || key >= 12) return;
    desiredKey = key;
    selectedPad.store(key);
    if (!audioBank || !audioBank->samples[(size_t) key] || key == activeKey) return;
    // Existing tails keep their positions and gains when another key arrives.
    const auto& sample = audioBank->samples[(size_t) key];
    if (gains[(size_t) key] <= 0 || phases[(size_t) key] >= sample->getLength() * sampleRateHz)
        rewindVoice(key);
    else
        sample->setDemand((juce::int64) (phases[(size_t) key] / sampleRateHz));
    activeKey = key;
    startGains = gains;
    transitionPosition = 0;
    transitionSamples = juce::jmax(1, (int) (sampleRateHz * parameters.getRawParameterValue("crossfade")->load()));
}
void PadPlayerProcessor::processBlock(juce::AudioBuffer<float>& output, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;
    const bool transportMode = isTransportMode();
    const bool loop = parameters.getRawParameterValue("loop")->load() >= 0.5f;
    if (transportMode) {
        bool hostPlaying = false;
        if (auto* playHead = getPlayHead())
            if (const auto position = playHead->getPosition()) hostPlaying = position->getIsPlaying();
        if (!hostPlaying) playback.store(Playback::stopped);
        else if (!isPlaying()) playback.store(Playback::starting);
    }
    const bool midiTrigger = parameters.getRawParameterValue("midiTrigger")->load() >= 0.5f;
    acquireBank();
    const int key = pendingKey.exchange(-1);
    if (key >= 0) beginTransition(key);
    else if (desiredKey >= 0) beginTransition(desiredKey);
    output.clear();
    std::array<float, 12> peaks {};
    const auto updateDemand = [this](int k, bool sounding) {
        if (auto* stream = audioBank->samples[(size_t) k].get()) {
            const auto frame = (juce::int64) (phases[(size_t) k] / sampleRateHz);
            stream->setDemand(sounding && frame < stream->getLength() ? frame : -1);
        }
    };
    for (int k = 0; k < 12; ++k)
        updateDemand(k, (isPlaying() || masterPosition > 0) && (gains[(size_t) k] > 0 || activeKey == k));
    auto event = midi.cbegin();
    const float volumeTarget = parameters.getRawParameterValue("volume")->load();
    const float volumeStep = 1.0f / (float) juce::jmax(1.0, sampleRateHz * 0.02);
    const float step = 1.0f / (float) juce::jmax(1.0, sampleRateHz * parameters.getRawParameterValue("fade")->load());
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
                const float tail = startGains[(size_t) k] * outgoing;
                gains[(size_t) k] = k == activeKey ? std::sqrt(tail * tail + incoming * incoming) : tail;
            }
        }
        if (masterPosition <= 0) continue;
        for (int k = 0; k < 12; ++k) {
            auto* sample = audioBank->samples[(size_t) k].get();
            if (!sample || gains[(size_t) k] <= 0) continue;
            auto& phase = phases[(size_t) k];
            const auto end = sample->getLength() * sampleRateHz;
            if (phase >= end) continue;
            const auto index = (juce::int64) (phase / sampleRateHz);
            const float fraction = !loop && index == sample->getLength() - 1
                ? 0.0f : (float) ((phase - index * sampleRateHz) / sampleRateHz);
            float frame[2] {};
            const bool ready = sample->readFrame(index, fraction, frame);
            auto& streamGain = streamGains[(size_t) k];
            if (ready) {
                streamGain = juce::jmin(1.0f, streamGain + 1.0f / 128);
                lastFrames[(size_t) k] = {frame[0], frame[1]};
                buffering[(size_t) k] = false;
            } else {
                if (!buffering[(size_t) k]) { underruns.fetch_add(1); buffering[(size_t) k] = true; }
                streamGain = juce::jmax(0.0f, streamGain - 1.0f / 128);
                frame[0] = lastFrames[(size_t) k][0]; frame[1] = lastFrames[(size_t) k][1];
            }
            for (int ch = 0; ch < output.getNumChannels(); ++ch) {
                const float value = frame[juce::jmin(ch, 1)] * gains[(size_t) k] * masterGain * streamGain / std::sqrt(12.0f);
                output.addSample(ch, i, value);
                peaks[(size_t) k] = juce::jmax(peaks[(size_t) k], std::abs(value));
            }
            if (ready) {
                // Whole-Hz rates advance in integer steps, so fractional frame error cannot move the wrap.
                phase += sample->getSampleRate();
                if (phase >= end) {
                    if (loop) phase = std::fmod(phase, end);
                    else if (k == activeKey && !transportMode) {
                        auto running = Playback::running;
                        playback.compare_exchange_strong(running, Playback::stopped);
                    }
                }
            } else {
                sample->setDemand(index);
            }
        }
    }
    // Capture short peaks between UI ticks, then release smoothly over 100 ms.
    const float meterRelease = (float) std::exp(-output.getNumSamples() / (sampleRateHz * 0.1));
    for (int k = 0; k < 12; ++k) {
        const float level = masterGain > 0 && gains[(size_t) k] > 0
            ? juce::jmax(peaks[(size_t) k], padLevels[(size_t) k].load() * meterRelease) : 0;
        padLevels[(size_t) k].store(level);
        updateDemand(k, masterPosition > 0 && gains[(size_t) k] > 0);
    }
    midi.clear();
}
juce::AudioProcessorEditor* PadPlayerProcessor::createEditor(){return new PadPlayerEditor(*this);}
void PadPlayerProcessor::getStateInformation(juce::MemoryBlock& dest) {
    auto xml=std::make_unique<juce::XmlElement>("PadPlayer");
    xml->setAttribute("playing",isPlaying());
    xml->setAttribute("selectedKey", selectedPad.load());
    const juce::ScopedLock lock(fileLock);
    for(int k=0;k<12;++k) xml->setAttribute("file"+juce::String(k),files[(size_t)k].getFullPathName());
    xml->addChildElement(parameters.copyState().createXml().release());
    copyXmlToBinary(*xml,dest);
}
void PadPlayerProcessor::setStateInformation(const void* data,int size) {
    auto xml=getXmlFromBinary(data,size);
    if(!xml||!xml->hasTagName("PadPlayer"))return;
    for(int k=0;k<12;++k) loadFile(k, juce::File(xml->getStringAttribute("file"+juce::String(k))));
    const int selected = juce::jlimit(0, 11, xml->getIntAttribute("selectedKey", 0));
    if (auto* parameterXml = xml->getChildByName("PARAMETERS")) {
        auto state = juce::ValueTree::fromXml(*parameterXml);
        const auto setValue = [&state](const juce::String& id, float value) {
            auto child = state.getChildWithProperty("id", id);
            if (!child.isValid()) { child = juce::ValueTree("PARAM"); child.setProperty("id", id, nullptr); state.addChild(child, -1, nullptr); }
            child.setProperty("value", value, nullptr);
        };
        if (!state.getChildWithProperty("id", "midiTrigger").isValid()) setValue("midiTrigger", 0);
        if (!state.getChildWithProperty("id", "playbackMode").isValid()) setValue("playbackMode", 0);
        if (!state.getChildWithProperty("id", "loop").isValid()) setValue("loop", 1);
        setValue("play", 0); // A restored concert must never start sounding unexpectedly.
        for (int k = 0; k < 12; ++k) setValue(getPadParameterID(k), k == selected ? 1.0f : 0.0f);
        parameters.replaceState(state);
    }
    if (xml->getChildByName("PARAMETERS") == nullptr)
        parameters.getParameter("loop")->setValueNotifyingHost(1);
    playback.store(Playback::stopped);
    selectedPad.store(selected);
    pendingKey.store(selected);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PadPlayerProcessor(); }
