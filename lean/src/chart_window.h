#pragma once

// Shared time-window calculation for the GPS details charts. Keeping it here
// makes the range, right-edge anchoring and visible-data test unit-testable.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace chart_window
{
constexpr int kMinSeconds = 10;
constexpr int kMaxSeconds = 3600;
constexpr int kDefaultSeconds = 600;
constexpr uint64_t kTicksPerSecond = 10000000ULL;

struct Span
{
    bool has_data = false;
    uint64_t newest = 0;
    uint64_t oldest = 0;
    double seconds = 10.0;
};

inline Span compute(uint64_t earliest, uint64_t newest, int requested_seconds)
{
    Span span;
    if (newest == 0)
        return span;
    span.has_data = true;
    span.newest = newest;
    const int requested = std::clamp(requested_seconds, kMinSeconds, kMaxSeconds);
    uint64_t data_earliest = earliest;
    if (data_earliest == UINT64_MAX || data_earliest > newest)
        data_earliest = newest;
    const double data_span = newest > data_earliest
        ? static_cast<double>(newest - data_earliest) / static_cast<double>(kTicksPerSecond)
        : 0.0;
    span.seconds = std::min(static_cast<double>(requested), std::max(10.0, data_span));
    const uint64_t window_ticks = static_cast<uint64_t>(span.seconds * kTicksPerSecond);
    span.oldest = newest > window_ticks ? newest - window_ticks : 0;
    return span;
}

inline bool contains(const Span& span, uint64_t when)
{
    return span.has_data && when >= span.oldest && when <= span.newest;
}

// Nice axis range for one chart series. The range always includes zero so a
// baseline tick is available, uses 1/2/2.5/5 x 10^n steps, and retries with a
// coarser target until at most 10 ticks fit, keeping labels readable. Returns
// the tick count (both ends included); 0 when the input is not usable.
inline int nice_axis_range(double data_min, double data_max, int target_divisions,
                           double& low, double& high, double& step)
{
    step = 0.0;
    low = 0.0;
    high = 0.0;
    if (!std::isfinite(data_min) || !std::isfinite(data_max))
        return 0;
    double lo0 = std::min(0.0, data_min);
    double hi0 = std::max(0.0, data_max);
    if (hi0 - lo0 < 1e-12)
        hi0 = lo0 + 1.0;
    int target = std::clamp(target_divisions, 2, 12);
    for (;;)
    {
        const double raw = (hi0 - lo0) / static_cast<double>(target);
        const double magnitude = std::pow(10.0, std::floor(std::log10(raw)));
        const double normalized = raw / magnitude;
        double multiplier = 10.0;
        if (normalized <= 1.0) multiplier = 1.0;
        else if (normalized <= 2.0) multiplier = 2.0;
        else if (normalized <= 2.5) multiplier = 2.5;
        else if (normalized <= 5.0) multiplier = 5.0;
        step = multiplier * magnitude;
        low = std::floor(lo0 / step) * step;
        high = std::ceil(hi0 / step) * step;
        if (high <= low)
            high = low + step;
        const int ticks = static_cast<int>(std::lround((high - low) / step)) + 1;
        if (ticks <= 10 || target <= 2)
            return ticks;
        --target;
    }
}
}
