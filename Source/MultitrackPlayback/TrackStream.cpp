// SPDX-License-Identifier: AGPL-3.0-only
// Copyright (C) 2026 Seth Jeffery

#include "TrackStream.h"
#include <cmath>
#include <stdexcept>

TrackStream::TrackStream(const juce::File& source, std::unique_ptr<juce::AudioFormatReader> sourceReader)
    : Thread("Pad disk reader"), file(source), rate(sourceReader->sampleRate),
      length(sourceReader->lengthInSamples), reader(std::move(sourceReader)) {
    formats.registerBasicFormats();
    const int count = (int) juce::jmin<juce::int64>(length, openingFrames);
    opening.setSize(2, count + 1);
    if (!decode(opening, 0, count + 1)) throw std::runtime_error("Could not decode opening audio");
    startThread();
}

TrackStream::~TrackStream() { stopThread(-1); }

size_t TrackStream::getBufferBytes() const noexcept {
    return (size_t) (opening.getNumSamples() + pageCount * (pageFrames + 1)) * 2 * sizeof(float);
}

bool TrackStream::decode(juce::AudioBuffer<float>& target, juce::int64 start, int count) {
    int written = 0;
    while (written < count && !threadShouldExit()) {
        const auto position = (start + written) % length;
        const int amount = (int) juce::jmin<juce::int64>(count - written, length - position);
        if (!reader->read(&target, written, amount, position, true, true)) return false;
        written += amount;
    }
    if (written != count) return false;
    for (int ch = 0; ch < 2; ++ch) {
        auto* data = target.getWritePointer(ch);
        for (int i = 0; i < count; ++i)
            data[i] = std::isfinite(data[i]) ? juce::jlimit(-1.0f, 1.0f, data[i]) : 0;
    }
    return true;
}

bool TrackStream::readFrame(juce::int64 frame, float fraction, float* stereo) noexcept {
    const juce::AudioBuffer<float>* data = nullptr;
    int offset = (int) (frame % pageFrames);
    if (frame < opening.getNumSamples() - 1) {
        data = &opening;
        offset = (int) frame;
    } else {
        const auto number = frame / pageFrames;
        for (int i = 0; i < pageCount; ++i) {
            auto& page = pages[(size_t) i];
            if (page.number.load() != number) continue;
            // Publish protection before verifying that the worker hasn't recycled this page.
            hazard.store(i);
            if (page.number.load() == number) { data = &page.audio; break; }
            hazard.store(-1);
        }
    }
    if (!data) return false;
    for (int ch = 0; ch < 2; ++ch) {
        const auto* values = data->getReadPointer(ch);
        stereo[ch] = values[offset] + fraction * (values[offset + 1] - values[offset]);
    }
    hazard.store(-1);
    return true;
}

bool TrackStream::fillPage(juce::int64 number, const std::array<juce::int64, pageCount>& wanted) {
    for (auto& page : pages) if (page.number.load() == number) return false;
    for (int i = 0; i < pageCount; ++i) {
        auto& page = pages[(size_t) i];
        const auto old = page.number.load();
        if (std::find(wanted.begin(), wanted.end(), old) != wanted.end()) continue;
        // Invalidate first: a consumer arriving later must fail its verification.
        page.number.store(-1);
        if (hazard.load() == i) continue;
        if (!decode(page.audio, number * pageFrames, pageFrames + 1)) {
            readError.store(true);
            return false;
        }
        page.number.store(number);
        return true;
    }
    return false;
}

void TrackStream::run() {
    auto idleSince = juce::Time::getMillisecondCounter();
    while (!threadShouldExit()) {
#if defined(MULTITRACK_PLAYBACK_TESTING)
        if (paused.load()) { wait(2); continue; }
#endif
        const auto frame = demand.load();
        if (frame < 0 || length <= openingFrames) {
            if (reader && juce::Time::getMillisecondCounter() - idleSince >= 250) {
                reader.reset();
                readerOpen.store(false);
            }
            wait(20);
            continue;
        }
        idleSince = juce::Time::getMillisecondCounter();
        if (!reader) {
            reader.reset(formats.createReaderFor(file));
            readerOpen.store(reader != nullptr);
            if (!reader) { readError.store(true); wait(100); continue; }
        }
        const auto first = juce::jmax<juce::int64>(frame, openingFrames) / pageFrames;
        const auto count = (length + pageFrames - 1) / pageFrames;
        const auto head = headDemand.load();
        const auto second = juce::jmax<juce::int64>(head, openingFrames) / pageFrames;
        // During long overlaps, keep a current page and a read-ahead page for each position.
        const std::array<juce::int64, pageCount> wanted {
            first % count, (first + 1) % count,
            (head >= 0 ? second : first + 2) % count,
            (head >= 0 ? second + 1 : first + 2) % count
        };
        bool filled = false;
        for (const auto number : wanted) {
            if (number * pageFrames < openingFrames) continue;
            filled |= fillPage(number, wanted);
            if (threadShouldExit()) break;
        }
        wait(filled ? 1 : 2);
    }
}
