// Offline tests for the UBX-TIM-TP decoder using a real LBE-Mini payload.
#include "../src/gpsdo.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cwchar>

namespace
{
int g_failures = 0;
int g_passes = 0;

void check(bool condition, const char* name)
{
    if (condition) { ++g_passes; std::printf("[PASS] %s\n", name); }
    else { ++g_failures; std::printf("[FAIL] %s\n", name); }
}

bool near_int64(int64_t actual, int64_t expected, int64_t tolerance)
{
    return actual >= expected - tolerance && actual <= expected + tolerance;
}

} // namespace

int main()
{
    // Captured from LBE-Mini fw 1.17: week 2451, TOW 54871908 ms, GNSS timebase,
    // UTC available, RAIM active, valid qErr, flags 0x0a.
    const uint8_t captured[] = {
        0x64, 0x47, 0x45, 0x03, 0xe0, 0xdb, 0x10, 0xf3,
        0x3a, 0xdf, 0xff, 0xff, 0x93, 0x09, 0x0a, 0x00
    };
    GpsDoTimePulse pulse;
    const bool parsed = gpsdo_parse_timtp(captured, sizeof(captured), pulse);
    check(parsed && pulse.valid, "decode real TIM-TP payload");
    check(pulse.week == 2451, "TIM-TP week");
    check(pulse.tow_ms == 54871908U, "TIM-TP time-of-week milliseconds");
    check(pulse.sub_ms == 4077968352U, "TIM-TP fractional millisecond");
    check(pulse.qerr_ps == -8390, "TIM-TP signed qErr");
    check(pulse.qerr_valid, "TIM-TP qErr marked valid when bit 4 is clear");
    check(pulse.time_base_utc == false, "TIM-TP GNSS time base");
    check(pulse.utc_available, "TIM-TP UTC availability flag");
    check(pulse.raim_active, "TIM-TP RAIM active state");
    check(pulse.utc_valid, "TIM-TP converts GNSS time base to UTC");
    check(near_int64(pulse.utc_unix_ns, 1798384453908949476LL, 5),
          "TIM-TP UTC epoch includes 18 s GPS-UTC leap offset and fractional ms");

    uint8_t utc_capture[16] = {};
    for (int i = 0; i < 16; ++i) utc_capture[i] = captured[i];
    utc_capture[14] = 0x0b; // UTC time base (bit 0) + UTC available + RAIM active
    GpsDoTimePulse utc_pulse;
    check(gpsdo_parse_timtp(utc_capture, sizeof(utc_capture), utc_pulse) &&
          utc_pulse.time_base_utc && utc_pulse.utc_valid,
          "TIM-TP UTC time-base path accepted");
    check(near_int64(utc_pulse.utc_unix_ns, 1798384471908949476LL, 5),
          "TIM-TP UTC time base is not shifted by the GNSS leap offset");

    uint8_t no_utc[16] = {};
    for (int i = 0; i < 16; ++i) no_utc[i] = captured[i];
    no_utc[14] = 0x00;
    GpsDoTimePulse no_utc_pulse;
    check(gpsdo_parse_timtp(no_utc, sizeof(no_utc), no_utc_pulse) &&
          no_utc_pulse.valid && !no_utc_pulse.utc_valid,
          "TIM-TP without UTC availability is flagged, not fabricated");

    uint8_t bad_qerr[16] = {};
    for (int i = 0; i < 16; ++i) bad_qerr[i] = captured[i];
    bad_qerr[14] = 0x1a; // qErrInvalid bit set
    GpsDoTimePulse bad_qerr_pulse;
    check(gpsdo_parse_timtp(bad_qerr, sizeof(bad_qerr), bad_qerr_pulse) &&
          !bad_qerr_pulse.qerr_valid,
          "TIM-TP qErrInvalid bit clears qErr validity");

    check(!gpsdo_parse_timtp(captured, 15, pulse), "short TIM-TP payload rejected");
    check(!gpsdo_parse_timtp(nullptr, 16, pulse), "null TIM-TP payload rejected");
    check(std::wcscmp(gpsdo_fix_text(3), L"3D fix") == 0, "fix type text");

    const double odd_samples[] = {3.0, -1.0, 5.0, 1.0, 4.0};
    check(gpsdo_median_pulse_offset(odd_samples, 5) == 3.0, "pulse median uses the middle sorted sample");
    const double even_samples[] = {4.0, 1.0, 3.0, 2.0};
    check(gpsdo_median_pulse_offset(even_samples, 4) == 2.5, "pulse median averages the two middle samples");
    const double late_reply[] = {0.0, 0.0, 100.0, 0.0, 0.0};
    check(gpsdo_median_pulse_offset(late_reply, 5) == 0.0, "pulse median rejects a late-reply outlier");
    const double max_hold_pattern[] = {-2.66, -2.66, -1.66, -2.66, -2.66};
    check(gpsdo_median_pulse_offset(max_hold_pattern, 5) == -2.66,
          "pulse median removes the best-sample max-hold step");
    check(gpsdo_median_pulse_offset(nullptr, 5) == 0.0 && gpsdo_median_pulse_offset(odd_samples, 0) == 0.0,
          "empty pulse filter returns zero");

    // ---- Device configuration image decoding (real 61-byte report from
    // serial ACBF7D2241, firmware 1.20, captured while streaming) ----
    const uint8_t baseline_report[] = {
        0x00, 0x03, 0x00, 0x02, 0xC4, 0x02, 0x00, 0x00, 0x00, 0x07,
        0x7F, 0x0C, 0x00, 0x07, 0x39, 0x00, 0x00, 0x39, 0x00, 0x00,
        0x00, 0x0F, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x40, 0x0D,
        0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0xD9, 0x9F, 0xFB, 0x63,
        0x81, 0x00, 0x81, 0x00, 0x00, 0x00, 0x00, 0x63, 0x00, 0x6B,
        0x00, 0x00, 0x05, 0x24, 0x00, 0x10, 0x01, 0x04, 0x24, 0x02,
        0x02
    };
    GpsDoDeviceConfig config;
    check(gpsdo_decode_config_image(baseline_report, sizeof(baseline_report), config),
          "config image decodes");
    check(config.fin_hz == 181250U, "config fin from LE24 at report[3..5]");
    check(config.n3 == 1U, "config N3 = stored + 1");
    check(config.n2_hs == 11U && config.n1_hs == 11U, "config N2_HS/N1_HS = stored + 4");
    check(config.n2_ls == 3200U, "config N2_LS = stored + 1");
    check(config.nc1_ls == 58U && config.nc2_ls == 58U, "config NC1_LS/NC2_LS = stored + 1");
    check(config.skew == 0 && config.bw == 15, "config skew and bandwidth");
    check(config.output_enabled && config.drive_ma == 8, "config output mask and drive level");
    check(config.output_hz == 10000000U, "config output frequency 181250*11*3200/(1*11*58) = 10 MHz");
    check(config.timecode_enabled && config.timecode_framerate == 1,
          "timecode byte 0x81 decodes as enabled at 25 FPS");
    check(config.timezone_quarters == 0 && config.timecode_fields_known,
          "timezone byte 0x00 decodes as UTC");
    check(config.raw_valid && config.raw[60] == baseline_report[60],
          "raw image preserved");

    uint8_t never_set[61] = {};
    for (size_t i = 0; i < sizeof(never_set); ++i) never_set[i] = baseline_report[i];
    never_set[42] = 0xFF; never_set[43] = 0xFF; never_set[44] = 0xFF; never_set[45] = 0xFF;
    GpsDoDeviceConfig unset;
    check(gpsdo_decode_config_image(never_set, sizeof(never_set), unset) &&
          unset.timecode_enabled && unset.timecode_framerate == 7 &&
          !unset.timecode_fields_known,
          "never-configured 0xFF timecode dword flags fields unknown");

    uint8_t tz_minus_one[61] = {};
    for (size_t i = 0; i < sizeof(tz_minus_one); ++i) tz_minus_one[i] = baseline_report[i];
    tz_minus_one[43] = 0x5C; // 92 -> 92 - 96 = -4 quarters = UTC-01:00
    GpsDoDeviceConfig minus_one;
    check(gpsdo_decode_config_image(tz_minus_one, sizeof(tz_minus_one), minus_one) &&
          minus_one.timezone_quarters == -4 && minus_one.timecode_fields_known,
          "timezone 0x5C decodes as UTC-01:00");

    uint8_t fps30_off[61] = {};
    for (size_t i = 0; i < sizeof(fps30_off); ++i) fps30_off[i] = baseline_report[i];
    fps30_off[42] = 0x02; // disabled, 30 FPS
    GpsDoDeviceConfig off30;
    check(gpsdo_decode_config_image(fps30_off, sizeof(fps30_off), off30) &&
          !off30.timecode_enabled && off30.timecode_framerate == 2 &&
          off30.timecode_fields_known,
          "timecode byte 0x02 decodes as disabled at 30 FPS");

    check(!gpsdo_decode_config_image(baseline_report, 43, config) &&
          !gpsdo_decode_config_image(nullptr, 61, config),
          "short or null config image rejected");

    // ---- PLL divider solver ----
    GpsDoPllSolution solution = gpsdo_solve_pll(181250U, 10000000U);
    check(solution.found && solution.achieved_hz == 10000000U,
          "solver finds exact 10 MHz solution at fin 181250");
    check(solution.n3 == 1U && solution.n2_hs >= 4U && solution.n2_hs <= 11U &&
          solution.n1_hs >= 4U && solution.n1_hs <= 11U,
          "solver N3/N2_HS/N1_HS within hardware range");
    check(solution.n2_ls >= 2U && solution.n2_ls <= (1U << 20) && (solution.n2_ls & 1U) == 0U &&
          (solution.nc1_ls == 1U || (solution.nc1_ls >= 2U && (solution.nc1_ls & 1U) == 0U)),
          "solver lower dividers even and in range");
    check(solution.nc2_ls == solution.nc1_ls, "solver copies NC2_LS from NC1_LS");
    check(solution.fosc_hz >= 4850000000ULL && solution.fosc_hz <= 6500000000ULL,
          "solver oscillator frequency inside the supported band");
    // Exactness check: fin * n2_hs * n2_ls == n3 * n1_hs * nc1_ls * achieved.
    check(static_cast<uint64_t>(solution.fin_hz) * solution.n2_hs * solution.n2_ls ==
          static_cast<uint64_t>(solution.n3) * solution.n1_hs * solution.nc1_ls *
          solution.achieved_hz,
          "solver solution is algebraically exact");

    solution = gpsdo_solve_pll(181250U, 12000000U);
    check(solution.found && solution.achieved_hz == 12000000U,
          "solver finds exact 12 MHz solution at fin 181250");
    solution = gpsdo_solve_pll(10000000U, 10000000U);
    check(solution.found && solution.achieved_hz == 10000000U,
          "solver finds exact unity solution at fin 10 MHz");
    check(!gpsdo_solve_pll(5000U, 10000000U).found, "solver rejects fin below 10 kHz");
    check(!gpsdo_solve_pll(181250U, 100U).found, "solver rejects output below 450 Hz");
    check(!gpsdo_solve_pll(181250U, 900000000U).found, "solver rejects output above 808 MHz");

    // ---- Timezone combo helpers ----
    check(gpsdo_timezone_combo_index(0) == 47 && gpsdo_timezone_from_combo_index(47) == 0,
          "timezone index 47 is UTC");
    check(gpsdo_timezone_combo_index(-47) == 0 && gpsdo_timezone_combo_index(48) == 95,
          "timezone index 0 is UTC-11:45 and 95 is UTC+12:00");
    check(gpsdo_timezone_from_combo_index(-5) == -47 && gpsdo_timezone_from_combo_index(200) == 48,
          "timezone combo index clamps to range");
    bool timezone_round_trip = true;
    for (int quarters = -47; quarters <= 48; ++quarters)
        timezone_round_trip = timezone_round_trip &&
            gpsdo_timezone_from_combo_index(gpsdo_timezone_combo_index(quarters)) == quarters;
    check(timezone_round_trip, "timezone combo index round-trips for all 96 items");

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
