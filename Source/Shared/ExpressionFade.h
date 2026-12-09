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

// Restore an interrupted fade only when the next start will not send a new ramp on its channel.
class HeldExpression {
public:
    void hold(int channel, int restingLevel)
    {
        outputChannel = channel;
        level = restingLevel;
    }

    template<class Emit> void resume(int channel, bool fadingIn, Emit emit)
    {
        if (outputChannel != 0 && (outputChannel != channel || !fadingIn))
            emit(outputChannel, level);
        outputChannel = 0;
    }

private:
    int outputChannel = 0;
    int level = 127;
};
}
