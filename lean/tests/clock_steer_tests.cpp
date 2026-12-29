// Offline tests for the GPSDO clock-rate controller math (no OS clock changes).
#include "../src/clock_steer.h"

#include <cmath>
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

bool near(double actual, double expected, double tolerance)
{
    return std::fabs(actual - expected) <= tolerance;
}

RateSteerSettings settings_for(double deadband_ms = 0.5)
{
    RateSteerSettings settings;
    settings.time_constant_s = 90.0;
    settings.max_adjustment_ppm = 100.0;
    settings.deadband_ms = deadband_ms;
    settings.step_threshold_ms = 25.0;
    return settings;
}

// Simulate a host oscillator with the given raw error (ppm) and a controller.
// Returns the final phase error in ms after the given number of 12.2 s blocks.
double simulate(RateSteerController& controller, double oscillator_ppm, double start_error_ms,
                int blocks, double deadband_ms)
{
    const RateSteerSettings settings = settings_for(deadband_ms);
    double error_ms = start_error_ms;
    const double dt_s = 12.2;
    for (int i = 0; i < blocks; ++i)
    {
        const uint64_t now_ms = static_cast<uint64_t>(i) * 12200ULL;
        const RateSteerDecision decision = controller.update(error_ms, now_ms, settings);
        if (decision.step_requested)
            return 1e9;
        error_ms -= (oscillator_ppm + decision.adjustment_ppm) * dt_s / 1000.0;
    }
    return error_ms;
}

} // namespace

int main()
{
    {
        RateSteerController controller;
        const RateSteerSettings settings = settings_for();
        const RateSteerDecision decision = controller.update(0.0, 0, settings);
        check(!decision.step_requested && near(decision.adjustment_ppm, 0.0, 1e-12),
              "zero phase error asks for no rate correction");
        const RateSteerDecision positive = controller.update(1.0, 12200, settings);
        const double expected = 1000.0 / 90.0 + (1000.0 / 90.0) * 12.2 / 360.0;
        check(!positive.step_requested && near(positive.adjustment_ppm, expected, 0.002),
              "positive error speeds the clock up by the expected PI increment");
        const RateSteerDecision negative = controller.update(-1.0, 24400, settings);
        check(negative.adjustment_ppm < 0.0, "negative error asks for a slower clock");
    }
    {
        RateSteerController controller;
        const RateSteerSettings settings = settings_for(0.5);
        const RateSteerDecision first = controller.update(0.4, 0, settings);
        const RateSteerDecision second = controller.update(0.4, 12200, settings);
        check(near(first.adjustment_ppm, 0.0, 1e-12) && near(second.adjustment_ppm, 0.0, 1e-12),
              "phase error inside the deadband is gated out");
        check(near(controller.integral_ppm(), 0.0, 1e-12),
              "deadband prevents integrator wind-up");
        const RateSteerDecision outside = controller.update(1.0, 24400, settings);
        check(outside.adjustment_ppm > 10.0, "error outside the deadband acts at once");
    }
    {
        RateSteerController controller;
        const RateSteerSettings settings = settings_for();
        const RateSteerDecision huge = controller.update(30.0, 0, settings);
        check(huge.step_requested && near(huge.step_ms, 30.0, 1e-12),
              "a large phase error still requests one direct step");
        const RateSteerDecision clamped = controller.update(10.0, 12200, settings);
        check(!clamped.step_requested && near(clamped.adjustment_ppm, 100.0, 0.001),
              "rate adjustment is clamped to the configured slew");
        const double learned_before_step = controller.integral_ppm();
        const RateSteerDecision step_again = controller.update(30.0, 24400, settings);
        check(step_again.step_requested && near(controller.integral_ppm(), learned_before_step, 1e-12),
              "a step request does not change the learned rate");
    }
    {
        RateSteerController controller;
        const RateSteerSettings settings = settings_for(0.1);
        double error_ms = simulate(controller, -30.0, 2.0, 150, 0.1);
        check(std::fabs(error_ms) < 0.2, "30 ppm slow oscillator converges toward zero phase");
        check(near(controller.integral_ppm(), 30.0, 1.5),
              "integrator learns the oscillator's 30 ppm error");
        const RateSteerDecision held = controller.update(0.0, 150ULL * 12200ULL, settings);
        check(near(held.adjustment_ppm, controller.integral_ppm(), 1e-12) &&
              controller.integral_ppm() > 25.0,
              "learned frequency correction keeps running inside the deadband");
    }
    {
        RateSteerController controller;
        double error_ms = simulate(controller, 25.0, -1.5, 180, 0.1);
        check(std::fabs(error_ms) < 0.2 && near(controller.integral_ppm(), -25.0, 1.5),
              "fast oscillator is learned symmetrically");
    }
    {
        RateSteerController controller;
        const RateSteerSettings settings = settings_for();
        (void)controller.update(1.0, 0, settings);
        (void)controller.update(1.0, 121000, settings);
        check(near(controller.integral_ppm(), 0.0, 1e-12),
              "a long timing gap does not wind the integrator");
        controller.reset();
        check(near(controller.integral_ppm(), 0.0, 1e-12), "reset clears learned rate");
        const RateSteerDecision after_reset = controller.update(0.0, 0, settings);
        check(near(after_reset.adjustment_ppm, 0.0, 1e-12), "reset forgets the previous timestamp");
    }
    {
        const uint64_t increment = 10000000;
        uint64_t ticks = 0;
        check(clock_rate_ticks_for_ppm(increment, 0.0, &ticks) && ticks == increment,
              "0 ppm maps to the nominal time increment");
        check(clock_rate_ticks_for_ppm(increment, 100.0, &ticks) && ticks < increment,
              "+100 ppm lowers the raw precise adjustment (speeds the clock up)");
        check(near(clock_rate_effective_ppm(increment, ticks), 100.0, 0.1),
              "+100 ppm round-trips through the reciprocal conversion");
        check(clock_rate_ticks_for_ppm(increment, -100.0, &ticks) && ticks > increment,
              "-100 ppm raises the raw precise adjustment (slows the clock down)");
        check(near(clock_rate_effective_ppm(increment, ticks), -100.0, 0.1),
              "-100 ppm round-trips through the reciprocal conversion");
        check(!clock_rate_ticks_for_ppm(increment, -1000000.0, &ticks),
              "reject a non-positive frequency factor");
        check(!clock_rate_ticks_for_ppm(0, 100.0, &ticks),
              "reject a zero time increment");
        check(std::isnan(clock_rate_effective_ppm(increment, 0)),
              "zero adjustment ticks has no effective rate");
    }

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
