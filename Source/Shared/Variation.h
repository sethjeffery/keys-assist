// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <utility>

namespace keys_assist {
struct Variation {
    double base=0, amount=0;

    static Variation fromEndpoints(double first,double second) {
        return {(first+second)*.5,std::abs(second-first)*.5};
    }

    std::pair<double,double> bounds(double minimum,double maximum) const {
        return {std::clamp(base-amount,minimum,maximum),
                std::clamp(base+amount,minimum,maximum)};
    }
};
}
