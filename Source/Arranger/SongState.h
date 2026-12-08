// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Song.h"

namespace juce { class ValueTree; }

namespace arranger {
juce::ValueTree encodeSong(const Song&);
bool decodeSong(const juce::ValueTree&, Song&);
}
