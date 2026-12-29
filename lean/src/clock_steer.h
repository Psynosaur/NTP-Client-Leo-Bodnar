#pragma once

// Pure phase/frequency steering math for the GPSDO clock-rate mode.
// No Windows calls live here so the control loop can be tested offline.

#include <cstdint>

struct RateSteerSettings
{
    double time_constant_s = 90.0;      // phase-correction time constant
    double max_adjustment_ppm = 100.0;  // clamp on |clock rate adjustment|
    double deadband_ms = 0.5;           // gated phase error; integral is held inside
    double step_threshold_ms = 25.0;    // larger errors still need a direct step
};

struct RateSteerDecision
{
    bool step_requested = false;
    double step_ms = 0.0;          // offset to add with SetSystemTime when stepping
    double adjustment_ppm = 0.0;   // requested rate adjustment relative to nominal
};

// On Windows the precise clock adjustment is a ticks-per-second-of-system-time
// value. It is reciprocal to clock speed: a value above the time increment makes
// the clock slower, and one below makes it faster. Convert between the requested
// speed in ppm and the raw DWORD64 passed to SetSystemTimeAdjustmentPrecise.
bool clock_rate_ticks_for_ppm(uint64_t time_increment, double requested_ppm,
                               uint64_t* time_adjustment_ticks) noexcept;
double clock_rate_effective_ppm(uint64_t time_increment,
                                uint64_t time_adjustment_ticks) noexcept;

// A slow PI phase loop. Positive error means the PC is behind the reference, so
// the controller speeds the clock up. The integral term learns the oscillator's
// frequency error; the proportional term trims phase. Both are in ppm.
class RateSteerController
{
public:
    void reset() noexcept;
    RateSteerDecision update(double error_ms, uint64_t now_ms,
                            const RateSteerSettings& settings) noexcept;

    double integral_ppm() const noexcept { return integral_ppm_; }

private:
    double integral_ppm_ = 0.0;
    uint64_t last_ms_ = 0;
    bool have_last_ = false;
};
