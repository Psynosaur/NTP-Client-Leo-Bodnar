#include "clock_steer.h"

#include <algorithm>
#include <cmath>
#include <limits>

bool clock_rate_ticks_for_ppm(uint64_t time_increment, double requested_ppm,
                               uint64_t* time_adjustment_ticks) noexcept
{
    if (time_adjustment_ticks == nullptr || time_increment == 0 ||
        !std::isfinite(requested_ppm))
        return false;
    const long double factor = 1.0L + static_cast<long double>(requested_ppm) / 1000000.0L;
    if (!(factor > 0.0L))
        return false;
    // Reciprocal: larger adjustment means fewer system seconds per performance tick.
    const long double desired = static_cast<long double>(time_increment) / factor;
    if (!std::isfinite(desired) || desired < 0.5L ||
        desired > static_cast<long double>(std::numeric_limits<long long>::max()))
        return false;
    *time_adjustment_ticks = static_cast<uint64_t>(std::llround(desired));
    return *time_adjustment_ticks != 0;
}

double clock_rate_effective_ppm(uint64_t time_increment,
                                uint64_t time_adjustment_ticks) noexcept
{
    if (time_increment == 0 || time_adjustment_ticks == 0)
        return std::numeric_limits<double>::quiet_NaN();
    return static_cast<double>(
        (static_cast<long double>(time_increment) /
         static_cast<long double>(time_adjustment_ticks) - 1.0L) * 1000000.0L);
}

void RateSteerController::reset() noexcept
{
    integral_ppm_ = 0.0;
    last_ms_ = 0;
    have_last_ = false;
}

RateSteerDecision RateSteerController::update(double error_ms, uint64_t now_ms,
                                                 const RateSteerSettings& settings) noexcept
{
    RateSteerDecision decision;
    if (!std::isfinite(error_ms))
        return decision;

    const double max_ppm = std::max(0.0, settings.max_adjustment_ppm);
    const double threshold_ms = std::max(0.0, settings.step_threshold_ms);
    if (std::fabs(error_ms) >= threshold_ms && threshold_ms > 0.0)
    {
        decision.step_requested = true;
        decision.step_ms = error_ms;
        last_ms_ = now_ms;
        have_last_ = true;
        return decision;
    }

    double dt_s = 0.0;
    if (have_last_ && now_ms > last_ms_)
        dt_s = static_cast<double>(now_ms - last_ms_) / 1000.0;
    last_ms_ = now_ms;
    have_last_ = true;

    const double deadband_ms = std::max(0.0, settings.deadband_ms);
    const double gated_ms = std::fabs(error_ms) < deadband_ms ? 0.0 : error_ms;
    const double time_constant_s = std::max(1.0, settings.time_constant_s);
    const double proportional_gain_ppm_per_ms = 1000.0 / time_constant_s;

    // TI = 4 * time constant. Freeze integration on time jumps so a sleep or
    // disconnected GPSDO cannot wind the integrator up in one step.
    if (gated_ms != 0.0 && dt_s > 0.0 && dt_s <= 120.0)
    {
        const double integral_time_s = 4.0 * time_constant_s;
        integral_ppm_ += proportional_gain_ppm_per_ms * gated_ms *
                         (dt_s / integral_time_s);
        integral_ppm_ = std::clamp(integral_ppm_, -max_ppm, max_ppm);
    }

    decision.adjustment_ppm = std::clamp(
        integral_ppm_ + proportional_gain_ppm_per_ms * gated_ms,
        -max_ppm, max_ppm);
    return decision;
}
