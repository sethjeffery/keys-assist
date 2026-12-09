// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace keys_assist {
inline constexpr int expressionCC = 11;
inline constexpr double fadeUpdateSeconds = .075;

inline int64_t fadeSamples(double seconds, double rate)
{
    return seconds > 0 ? std::max<int64_t>(1, std::llround(seconds * rate)) : 0;
}

inline int fadedExpression(int level, int64_t elapsed, int64_t duration)
{
    if (elapsed >= duration) return level;
    return (int) std::lround(level * (double) elapsed / (double) duration);
}
}
