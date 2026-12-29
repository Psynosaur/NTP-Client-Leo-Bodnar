// Offline tests for the configurable GPS details chart time window.
#include "../src/chart_window.h"

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace
{
int g_failures = 0;
int g_passes = 0;

void check(bool condition, const char* name)
{
    if (condition) { ++g_passes; std::printf("[PASS] %s\n", name); }
    else { ++g_failures; std::printf("[FAIL] %s\n", name); }
}
}

int main()
{
    using namespace chart_window;
    const uint64_t now = 134429000000000000ULL;

    Span none = compute(UINT64_MAX, 0, 600);
    check(!none.has_data, "no samples yields no chart window");
    check(!contains(none, now), "empty window contains nothing");

    Span wide = compute(now - 600 * kTicksPerSecond, now, 600);
    check(wide.has_data && wide.newest == now, "window is anchored at the newest sample");
    check(wide.seconds == 600.0, "default window is 600 seconds");
    check(wide.oldest == now - 600 * kTicksPerSecond, "oldest edge is exactly 600 seconds back");
    check(contains(wide, wide.oldest) && contains(wide, now), "window contains both edges");
    check(!contains(wide, wide.oldest - 1), "window excludes samples before its oldest edge");

    Span short_window = compute(now - 600 * kTicksPerSecond, now, 120);
    check(short_window.seconds == 120.0, "arbitrary 120-second window is honored");
    check(short_window.oldest == now - 120 * kTicksPerSecond, "shorter window trims old data");

    Span startup = compute(now - 30 * kTicksPerSecond, now, 600);
    check(startup.seconds == 30.0 && startup.oldest == now - 30 * kTicksPerSecond,
          "startup shows available data instead of an empty requested window");

    Span very_early = compute(now - 2 * kTicksPerSecond, now, 600);
    check(very_early.seconds == 10.0, "very short history keeps the 10-second minimum span");

    Span no_early = compute(UINT64_MAX, now, 600);
    check(no_early.seconds == 10.0, "missing earliest bound is handled");

    Span low_clamp = compute(now - 1000 * kTicksPerSecond, now, 1);
    check(low_clamp.seconds == 10.0, "requested window is clamped to the minimum");
    Span high_clamp = compute(now - 100000 * kTicksPerSecond, now, 999999);
    check(high_clamp.seconds == 3600.0, "requested window is clamped to one hour");

    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nice_axis_range(-1.2, 0.4, 8, low, high, step);
        check(low <= -1.2 && high >= 0.4 && low <= 0.0 && high >= 0.0,
              "axis range always contains zero and the data");
        check(std::fabs(step - 0.2) < 1e-9, "step is a 1/2/2.5/5 x 10^n value (0.2)");
        check(ticks == 9 && ticks <= 10, "fine target keeps at most 10 ticks");
        const double low_mod = std::fmod(std::fabs(low), step);
        check(low_mod < 1e-9 || std::fabs(low_mod - step) < 1e-9,
              "low edge is a multiple of the step");
    }
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nice_axis_range(0.0, 16.0, 8, low, high, step);
        check(low == 0.0, "positive-only data pins the baseline at zero");
        check(step >= 1.0 && ticks <= 10, "wide positive data stays readable");
    }
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nice_axis_range(-5.0, -0.2, 8, low, high, step);
        check(high == 0.0, "negative-only data pins the baseline at zero");
        check(ticks >= 2, "negative-only data still yields ticks");
    }
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nice_axis_range(2.0, 2.0, 8, low, high, step);
        check(ticks >= 2 && high > low, "degenerate single-value data expands to a range");
    }
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nice_axis_range(-1.0e6, 1.0e6, 8, low, high, step);
        check(ticks <= 10 && step > 0.0, "huge spread falls back to at most 10 ticks");
    }
    {
        double low = 1.0, high = 2.0, step = 3.0;
        const int ticks = nice_axis_range(std::nan(""), 1.0, 8, low, high, step);
        check(ticks == 0 && step == 0.0, "non-finite input yields no axis");
        check(low == 0.0 && high == 0.0, "non-finite input leaves a safe range");
    }

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
