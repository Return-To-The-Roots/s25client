#pragma once
#include <algorithm>
#include <cmath>

namespace broodMill {
constexpr unsigned frames = 128;
constexpr unsigned firstImage = 1000;
// Existing work event spans 120 units. The original stationary windows are
// 0..4 and 116..120. Integrate a smooth speed ramp over the active interval;
// four complete turns land exactly on the stationary blade pose.
inline unsigned frame(unsigned eventSubstep)
{
    const double t = std::clamp(eventSubstep / 256.0 - 4.0, 0.0, 112.0);
    constexpr double ramp = 8.0, travel = 104.0;
    const auto integral = [](double x) { return x*x*x/64.0 - x*x*x*x/1024.0; };
    const double angle = t < ramp ? integral(t) : t > 112.0-ramp ? travel-integral(112.0-t) : t-ramp/2;
    return static_cast<unsigned>(std::lround(angle / travel * 4.0 * frames)) % frames;
}
}
