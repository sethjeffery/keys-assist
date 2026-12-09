// SPDX-License-Identifier: AGPL-3.0-only
#include "SongState.h"
#include <JuceHeader.h>
#include <numeric>

namespace arranger {
namespace {
constexpr int stateVersion = 1;
constexpr int64_t maxPatternTicks = 64 * 32 * ppq;
}

void validateSong(Song& song) {
    song.name.back() = 0;
    std::array<bool, 8> seen{};
    for (int slot : song.order) {
        if (slot < 0 || slot >= (int) seen.size() || seen[(size_t) slot]) {
            std::iota(song.order.begin(), song.order.end(), 0);
            break;
        }
        seen[(size_t) slot] = true;
    }

    song.count = std::clamp(song.count, 1, (int) song.sections.size());
    song.transpose = std::clamp(song.transpose, -12, 12);
    song.channel = std::clamp(song.channel, 1, 16);
    song.grid = std::clamp(song.grid, 40, 3840);
    song.transition = std::clamp(song.transition, 0, 3);
    song.offsetMs = std::isfinite(song.offsetMs) ? std::clamp(song.offsetMs, -300.0, 300.0) : 0;
    song.tempo = std::isfinite(song.tempo) ? std::clamp(song.tempo, 20.0, 300.0) : 120;
    song.fadeIn = std::isfinite(song.fadeIn) ? std::clamp(song.fadeIn, 0.0, 60.0) : 0;
    if (std::none_of(song.sections.begin(), song.sections.begin() + song.count,
                     [](const Section& section) { return section.enabled; }))
        song.sections.front().enabled = true;

    for (auto& section : song.sections) {
        section.name.back() = 0;
        section.bars = std::clamp(section.bars, 1, 64);
        section.trigger = std::clamp(section.trigger, -1, 127);
        section.next = std::clamp(section.next, -1, song.count - 1);
        section.count = std::clamp(section.count, 0, maxNotes);
        for (int i = 0; i < section.count; ++i) {
            auto& note = section.notes[(size_t) i];
            note.pitch = std::clamp(note.pitch, 0, 127);
            note.velocity = std::clamp(note.velocity, 1, 127);
            note.start = std::clamp<int64_t>(note.start, 0, maxPatternTicks);
            note.duration = std::clamp<int64_t>(note.duration, 1, maxPatternTicks);
        }

        section.laneCount = std::clamp(section.laneCount, 0, maxLanes);
        std::array<bool, ccCount> usedControllers{};
        int validLanes = 0;
        for (int i = 0; i < section.laneCount; ++i) {
            auto& lane = section.lanes[(size_t) i];
            lane.cc = std::clamp(lane.cc, 0, ccCount - 1);
            if (usedControllers[(size_t) lane.cc])
                continue;
            usedControllers[(size_t) lane.cc] = true;
            lane.nodeCount = std::clamp(lane.nodeCount, 0, maxNodes);
            for (int j = 0; j < lane.nodeCount; ++j) {
                auto& node = lane.nodes[(size_t) j];
                node.tick = std::clamp<int64_t>(node.tick, 0, maxPatternTicks);
                node.value = std::clamp(node.value, 0, 127);
            }
            std::sort(lane.nodes.begin(), lane.nodes.begin() + lane.nodeCount,
                      [](const Node& a, const Node& b) { return a.tick < b.tick; });
            section.lanes[(size_t) validLanes++] = lane;
        }
        section.laneCount = validLanes;
    }
}

juce::ValueTree encodeSong(const Song& song) {
    juce::ValueTree root("Arranger");
    root.setProperty("version", stateVersion, nullptr);
    root.setProperty("name", juce::String(song.name.data()), nullptr);
    root.setProperty("count", song.count, nullptr);
    root.setProperty("transpose", song.transpose, nullptr);
    root.setProperty("channel", song.channel, nullptr);
    root.setProperty("grid", song.grid, nullptr);
    root.setProperty("transition", song.transition, nullptr);
    root.setProperty("passNotes", song.passNotes, nullptr);
    root.setProperty("passCC", song.passCC, nullptr);
    root.setProperty("offset", song.offsetMs, nullptr);
    root.setProperty("manual", song.manual, nullptr);
    root.setProperty("tempo", song.tempo, nullptr);
    root.setProperty("fadeIn", song.fadeIn, nullptr);

    for (int i = 0; i < song.count; ++i) {
        const auto& section = song.sections[(size_t) i];
        juce::ValueTree sectionState("Section");
        sectionState.setProperty("slot", i, nullptr);
        sectionState.setProperty("order", song.order[(size_t) i], nullptr);
        sectionState.setProperty("enabled", section.enabled, nullptr);
        sectionState.setProperty("name", juce::String(section.name.data()), nullptr);
        sectionState.setProperty("bars", section.bars, nullptr);
        sectionState.setProperty("trigger", section.trigger, nullptr);
        sectionState.setProperty("next", section.next, nullptr);
        for (int j = 0; j < section.count; ++j) {
            const auto& note = section.notes[(size_t) j];
            juce::ValueTree noteState("Note");
            noteState.setProperty("pitch", note.pitch, nullptr);
            noteState.setProperty("velocity", note.velocity, nullptr);
            noteState.setProperty("start", (juce::int64) note.start, nullptr);
            noteState.setProperty("duration", (juce::int64) note.duration, nullptr);
            sectionState.appendChild(noteState, nullptr);
        }

        juce::ValueTree automation("Automation");
        for (int j = 0; j < section.laneCount; ++j) {
            const auto& lane = section.lanes[(size_t) j];
            juce::ValueTree controller("Controller");
            controller.setProperty("cc", lane.cc, nullptr);
            for (int k = 0; k < lane.nodeCount; ++k) {
                const auto& node = lane.nodes[(size_t) k];
                juce::ValueTree nodeState("Node");
                nodeState.setProperty("tick", (juce::int64) node.tick, nullptr);
                nodeState.setProperty("value", node.value, nullptr);
                controller.appendChild(nodeState, nullptr);
            }
            automation.appendChild(controller, nullptr);
        }
        sectionState.appendChild(automation, nullptr);
        root.appendChild(sectionState, nullptr);
    }
    return root;
}

bool decodeSong(const juce::ValueTree& root, Song& song) {
    if (!root.hasType("Arranger") || (int) root["version"] != stateVersion)
        return false;

    std::snprintf(song.name.data(), song.name.size(), "%s",
                  root.getProperty("name", "Untitled song").toString().toRawUTF8());
    song.count = (int) root.getProperty("count", song.count);
    song.transpose = (int) root.getProperty("transpose", song.transpose);
    song.channel = (int) root.getProperty("channel", song.channel);
    song.grid = (int) root.getProperty("grid", song.grid);
    song.transition = (int) root.getProperty("transition", song.transition);
    song.passNotes = (bool) root.getProperty("passNotes", song.passNotes);
    song.passCC = (bool) root.getProperty("passCC", song.passCC);
    song.offsetMs = (double) root.getProperty("offset", song.offsetMs);
    song.manual = (bool) root.getProperty("manual", song.manual);
    song.tempo = (double) root.getProperty("tempo", song.tempo);
    song.fadeIn = (double) root.getProperty("fadeIn", 0.0);

    for (auto sectionState : root) {
        const int slot = (int) sectionState.getProperty("slot", -1);
        if (!sectionState.hasType("Section") || slot < 0 || slot >= (int) song.sections.size())
            continue;

        auto& section = song.sections[(size_t) slot];
        section.enabled = (bool) sectionState.getProperty("enabled", true);
        song.order[(size_t) slot] = (int) sectionState.getProperty("order", slot);
        std::snprintf(section.name.data(), section.name.size(), "%s", sectionState["name"].toString().toRawUTF8());
        section.bars = (int) sectionState.getProperty("bars", 1);
        section.trigger = (int) sectionState.getProperty("trigger", -1);
        section.next = (int) sectionState.getProperty("next", -1);
        for (auto note : sectionState)
            if (note.hasType("Note") && section.count < maxNotes)
                section.notes[(size_t) section.count++] = {
                    (int) note.getProperty("pitch", 60), (int) note.getProperty("velocity", 100),
                    (juce::int64) note.getProperty("start", 0), (juce::int64) note.getProperty("duration", 240)};

        for (auto controller : sectionState.getChildWithName("Automation")) {
            if (!controller.hasType("Controller") || section.laneCount >= maxLanes)
                continue;
            auto& lane = section.lanes[(size_t) section.laneCount++];
            lane.cc = (int) controller.getProperty("cc", 11);
            for (auto node : controller)
                if (node.hasType("Node") && lane.nodeCount < maxNodes)
                    lane.nodes[(size_t) lane.nodeCount++] = {
                        (juce::int64) node.getProperty("tick", 0), (int) node.getProperty("value", 64)};
        }
    }
    return true;
}
}
