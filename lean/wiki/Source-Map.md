# Source map

This page is the maintenance index for the lean NTP Client tree. Paths below are relative to the repository root; wiki-local links to repository files use ../src or ../tests.

## Runtime components

| File | Responsibility | Key entry points |
| --- | --- | --- |
| [src/gui.cpp](../src/gui.cpp) | Win32 GUI, controls, dialogs, main clock timer, chart histories, NTP worker, consensus orchestration, GPSDO pulse callback, calibration, rate-loop Windows integration | wWinMain, worker_main, handle_result, handle_gpsdo_message, gpsdo_monitor_callback, append_history, update_gpsdo_pulse_calibration, apply_gpsdo_rate_steering, toggle_running |
| [src/ntp_core.h](../src/ntp_core.h), [src/ntp_core.cpp](../src/ntp_core.cpp) | NTPv4 UDP client, header validation, timestamp metrics, delay/offset gates, server list, clock write and privilege guard | NtpClient::query, ntp_compute_metrics, ntp_delay_passes_filter, ntp_reference_delay_passes_filter, ntp_offset_passes_filter, ntp_set_system_clock, NtpSystemTimePrivilege |
| [src/ntp_consensus.h](../src/ntp_consensus.h), [src/ntp_consensus.cpp](../src/ntp_consensus.cpp) | Pure consensus math: lambda, Marzullo-style overlap, majority, inverse-lambda weighted offset | ntp_consensus_lambda_ms, ntp_compute_consensus |
| [src/clock_steer.h](../src/clock_steer.h), [src/clock_steer.cpp](../src/clock_steer.cpp) | Pure GPSDO PI controller and reciprocal precise-tick conversion; no OS calls | RateSteerController::update, clock_rate_ticks_for_ppm, clock_rate_effective_ppm |
| [src/gpsdo.h](../src/gpsdo.h), [src/gpsdo.cpp](../src/gpsdo.cpp) | Leo Bodnar Mini HID discovery and I/O, UBX stream setup, NAV-PVT/CLOCK/SAT parsing, TIM-TP decode, pulse median, device feature-report config and PLL solver | GpsDoMonitor, DeviceSession, gpsdo_parse_timtp, gpsdo_median_pulse_offset, gpsdo_read_device_config, gpsdo_write_device_config, gpsdo_solve_pll |
| [src/nmea.h](../src/nmea.h), [src/nmea.cpp](../src/nmea.cpp) | NMEA 0183 framing, talker selection, RMC/GGA/VTG/GSA/GSV parsing, USB CDC monitor and telemetry history | NmeaMonitor, parser and history types |
| [src/chart_window.h](../src/chart_window.h) | Shared GPS detail chart window and axis-range calculations | chart_window helpers |
| [src/cli.cpp](../src/cli.cpp) | Headless NTP loop and experimental read-only GPSDO/NMEA diagnostics | wmain, print_usage |
| [src/leo_experimental.h](../src/leo_experimental.h) | Default value for the experimental compile switch | NTP_LEO_EXPERIMENTAL |

## Behaviour to code lookup

| To change or understand... | Read |
| --- | --- |
| Which path owns the clock at START | toggle_running in src/gui.cpp (gpsdo_sync, shared_config.sync, g_gpsdo_clock_sync) |
| Per-reference scheduling and gate selection | worker_main in src/gui.cpp and the delay gate functions in src/ntp_core.cpp |
| Freshness limit and consensus call site | consensus_freshness_limit_ms and worker_main in src/gui.cpp |
| Error radius, overlap, majority, weighting | ntp_consensus_lambda_ms and ntp_compute_consensus in src/ntp_consensus.cpp |
| NTP target, deadband, sync interval | worker_main in src/gui.cpp; load_saved_settings in the same file for stored keys |
| Primary-only standby | worker_main in src/gui.cpp, the InsufficientSources/server_index 0 branch |
| Primary history delay and offset gates | append_history in src/gui.cpp; filter predicates in src/ntp_core.cpp |
| GPSDO discovery, UBX stream, TIM-TP polling | gpsdo_monitor_thread and DeviceSession in src/gpsdo.cpp |
| GPSDO UTC conversion and leap offset | gpsdo_parse_timtp and kGpsUtcLeapSeconds in src/gpsdo.cpp |
| Pulse calibration | update_gpsdo_pulse_calibration, load_gpsdo_pulse_calibration, save_gpsdo_pulse_calibration in src/gui.cpp |
| GPSDO steering and mode choice | gpsdo_monitor_callback in src/gui.cpp |
| PI math and raw tick conversion | RateSteerController::update and clock_rate_ticks_for_ppm in src/clock_steer.cpp |
| Rate apply, capture, restore | apply_gpsdo_rate_steering and restore_clock_rate_locked in src/gui.cpp |
| Device feature-report settings / PLL solver | gpsdo_decode_config_image, gpsdo_write_device_config, gpsdo_solve_pll in src/gpsdo.cpp |
| NTP packet validation and clock write | NtpClient::query and ntp_set_system_clock in src/ntp_core.cpp |
| NMEA sentence validity and expiry | src/nmea.cpp and tests/nmea_tests.cpp |

## Tests

| Test file | Focus |
| --- | --- |
| [tests/core_tests.cpp](../tests/core_tests.cpp) | NTP timestamp arithmetic, packet validation helpers, delay/offset gates, reference warm-up, server list, filter setting validation |
| [tests/ntp_consensus_tests.cpp](../tests/ntp_consensus_tests.cpp) | Consensus agreement, falsetickers, no majority, weighting, lambda clamp, min_sources, edge cases |
| [tests/clock_steer_tests.cpp](../tests/clock_steer_tests.cpp) | PI convergence, deadband, step threshold, clamp, long gaps, reciprocal ticks |
| [tests/gpsdo_tests.cpp](../tests/gpsdo_tests.cpp) | Captured TIM-TP payload, UTC/GNSS base, qErr, pulse median, device config decode, PLL solver |
| [tests/nmea_tests.cpp](../tests/nmea_tests.cpp) | NMEA framing, talkers, RMC/GGA validity, expiry, state |
| [tests/chart_window_tests.cpp](../tests/chart_window_tests.cpp) | GPS detail chart window and axis helpers |

## Build and resources

| File | Role |
| --- | --- |
| [build.ps1](../build.ps1) | Builds four executables and six tests with MinGW-w64, runs tests, copies README/License to dist |
| [res/app.rc](../res/app.rc) and resources | Windows icon/version/manifest resources, standard and experimental resource compilation |
| [README.md](../README.md) | User-facing feature and setup reference; this wiki expands its timing details |
| [LICENSE.txt](../LICENSE.txt) | License text and attribution notes |

## Attribution

The original LabWindows/CVI NTP-Client by Jakub Parez (parezj/NTP-Client) is the protocol/UI lineage; the lean build rewrites the protocol arithmetic and clock handling. GPSDO stream enable sequences and UBX behaviour were informed by wittend/lbe-142x and fantuz/lbgpsdo; the HID reader and parser here are native Win32 code. See the repository README and LICENSE for details.
