# GPSDO time pulse

The experimental build supports the **Leo Bodnar Mini GPS Reference Clock** (LBE-1419, USB 1DD2:2211; seen in development with firmware 1.17 and 1.20 and a 10.000 MHz output). This page describes the HID pulse path, its time math, the latency calibration, and the rate controller. The clock-ownership rules and interleaving with NTP are on [GPSDO system time + NTP consensus](GPSDO-System-Time-and-NTP-Consensus.md).

## Hardware boundary

- The Mini appears as a USB HID device. The client discovers it through Windows SetupAPI, reads product/manufacturer/serial strings, and uses HID feature reports for vendor commands and the HID input stream for UBX replies.
- The monitor enables the volatile UBX NAV-SAT, NAV-CLOCK, and NAV-PVT streams, then polls UBX TIM-TP from its reader loop with a 200 ms poll cadence. Enabling these streams is volatile; the monitor does not program the 10 MHz output, divider chain, or persisted device settings.
- If the device is absent or unplugged, the monitor reports it missing and retries every 1.5 s. The experimental GUI panel and device-settings menu entry are visible only while a Mini is connected.
- The USB HID interface does **not** provide a hardware 1PPS capture edge to the PC. TIM-TP arrives over USB and carries a pulse epoch. The receipt time is a Windows userspace timestamp, so USB and scheduler latency are part of the raw measurement.
- The optional NMEA serial interface is a separate read-only monitor. It never feeds this pulse path.

## UBX messages used

| Message | Use |
| --- | --- |
| NAV-PVT (0x01 0x07) | UTC fields and validity, fix type and flags, satellites, time accuracy tAcc, position and motion fields |
| NAV-CLOCK (0x01 0x22) | Receiver clock bias, drift, clock time accuracy, frequency accuracy |
| NAV-SAT (0x01 0x35) | Satellite list, C/N0, used flags, elevation and azimuth |
| TIM-TP (0x0D 0x01) | Time-pulse epoch, fractional millisecond, quantization error qErr, GPS week, time-base/UTC flags |

NAV-PVT UTC validity requires both date and time validity bits and a parseable calendar time. The pulse path independently requires TIM-TP UTC availability and a valid TOW. A valid receiver-side tAcc or qErr is reported as receiver information; it is not treated as host-clock accuracy.

## TIM-TP decoding and raw pulse offset

src/gpsdo.cpp parses the 16-byte TIM-TP payload:

```text
tow_ms      = little-endian uint32 at byte 0
sub_ms      = little-endian uint32 at byte 4
qerr_ps     = signed little-endian int32 at byte 8
week        = little-endian uint16 at byte 12
flags       = byte 14
time_base_utc = flags bit 0
utc_available = flags bit 1
raim_active   = bits 2..3 equal 2
qerr_valid    = flags bit 4 is clear
```

UTC validity requires utc_available and tow_ms below seven days of milliseconds. The pulse epoch is:

```text
seconds = 315964800 + week * 604800 + tow_ms / 1000
          + (sub_ms / 2^32) / 1000
if time_base_utc is false:
    seconds -= 18                  fixed GPS-UTC leap offset, in force since 2017-01-01
pulse.utc_unix_ns = round(seconds * 1,000,000,000)
```

The fixed 18 s leap offset is a code constant (kGpsUtcLeapSeconds). A future leap-second change would require a code update; the program does not obtain leap-second tables over the network.

When the report is processed, the monitor records a host UTC receipt time (GetSystemTimePreciseAsFileTime when available, otherwise GetSystemTimeAsFileTime). The raw pulse offset is:

```text
host_unix_ns = (received_filetime - 116444736000000000) * 100
raw_ms = (pulse.utc_unix_ns - host_unix_ns) / 1,000,000
```

A positive value means the pulse epoch is ahead of the host clock at the moment the HID report was read. A late USB reply raises host receipt time, pushing raw_ms lower. The UI calls the displayed filtered value “pulse offset”; the steering correction is this value plus latency minus target.

Freshness requires the pulse to be valid, have UTC, have a sane receipt time, and age less than the configured pulse freshness (default 2000 ms, range 100 to 60000 ms).

## Filters and what the UI sees

There are two independent median filters fed from the same pulse stream:

1. **Monitor callback steering filter.** A small ring receives raw_ms for fresh valid pulses while sync is active. Once N observations are present (default 15, range 3 to 64), the callback computes the median, clears its ring, and performs one steering decision. It does not steer on every partial window.
2. **GUI display/calibration filter.** On each GpsDoUiMessage with a fresh valid pulse, the GUI adds raw_ms to its own rolling median ring (same configured N window). It updates the displayed pulse offset, chart point, and the UI-side raw offset used by latency calibration. A direct clock step from the GPSDO path resets this display filter so the chart does not draw the step artifact.

The median rejects a single late-arrival outlier without the cyclic hold/drop behavior of the old max-hold filter. Changing the window resets the buffers. Connect/disconnect resets state as well.

## Pulse-latency calibration

NTP comparison is used to learn the stable USB delivery latency. In the GUI, when a fresh pulse is present and the primary NTP history accepts a server 1 reply, the calibration candidate is:

```text
candidate_latency_ms = primary_ntp_sample.offset_ms - ui_filtered_raw_pulse_offset_ms
```

Only candidates in 0 to 50 ms are accepted. The window defaults to 15 observations and the minimum to 5 (clamped to 2..window). Once the minimum is reached, the median of the available candidates becomes g_gpsdo_pulse_latency_ms and is marked valid. The value is applied to the displayed history and saved under the device serial's INI section. Saving happens on the first store, when the value changes by more than 0.02 ms, or after 30 s.

Why server 1 only? The code calls update_gpsdo_pulse_calibration from the primary server result handling path (after append_history), not from the consensus/truechimer combination. The consensus value and servers 2 through 5 are never used by calibration. This means the calibration anchor is the configured primary NTP reference, with its own display gates, not a majority time standard. If server 1 is absent or no primary sample is accepted, an existing per-serial or manual value remains in use; without one the latency is zero.

When **Auto-learn pulse latency from NTP** is off, the manual latency (0 to 50 ms) is loaded, marked valid, and used directly; automatic learning stops. Toggling auto-calibration off/on or changing calibration window/minimum updates the loaded state as described in [Configuration](Configuration.md).

## Steering

The steering input is one completed median window:

```text
correction_ms = median_raw_pulse_offset_ms + latency_ms - target_offset_ms
```

Target offset is shared with the NTP path (default 0 ms, range −1000 to +1000 ms). Positive correction means the PC is behind the reference.

### Mode selection

```mermaid
flowchart LR
  W["N pulse arrivals: median raw offset"] --> C["correction = median + latency - target"]
  C --> S{"Smooth rate steering on AND precise clock API available?"}
  S -->|Yes| T{"abs(correction) at least step threshold?"}
  T -->|Yes| ST["SetSystemTime(correction); PI integral unchanged"]
  T -->|No| PI["RateSteerController.update"]
  PI --> K["rate_ticks = round(increment / (1 + adjustment_ppm / 1e6))"]
  K --> P["SetSystemTimeAdjustmentPrecise(rate_ticks, FALSE)"]
  S -->|No| D{"First direct application OR abs(correction) at least GPSDO deadband?"}
  D -->|Yes| ST2["SetSystemTime(correction)"]
  D -->|No| H["No clock write"]
```

- **Smooth rate steering** is the default. It requires both GetSystemTimeAdjustmentPrecise and SetSystemTimeAdjustmentPrecise, resolved dynamically from kernelbase.dll. If either is unavailable, the callback takes the direct-step fallback path.
- **Step threshold** defaults to 25 ms (1 to 1000 ms). At or above it, the controller returns a step request without changing the integral; the GPSDO path calls ntp_set_system_clock(correction).
- **PI update** uses the deadband, time constant, and maximum slew from [SyncSettings]. Inside the deadband, the gated error is zero: the proportional kick is gone and the integrator is held, but the previously learned integral continues to be written as the clock adjustment.
- **Direct-step mode** (smooth steering off) applies on the first full window regardless of deadband, then only when absolute correction reaches the deadband. It is not rate control.

### Controller equations

Let e be correction in ms, dt the elapsed time in seconds since the previous non-step update (or since the last step), Tc = rate time constant (default 90 s), d = GPSDO steering deadband (default 0.5 ms), and M = maximum rate adjustment (default 100 ppm):

```text
Kp = 1000 / Tc                         ppm per ms
integral_time = 4 * Tc
e_gated = 0 when abs(e) < d, else e

if e_gated != 0 and 0 < dt <= 120:
    I = clamp(I + Kp * e_gated * dt / integral_time, -M, +M)

adjustment_ppm = clamp(I + Kp * e_gated, -M, +M)
```

If dt exceeds 120 s, that update does not integrate, so a sleep or disconnect cannot wind up the integrator. Integration is also skipped inside the deadband and on a step request. The maximum adjustment clamps both the integral and the final sum.

### Reciprocal Windows conversion

Windows' precise adjustment is ticks per nominal second, and raising it slows the clock. The code stores the original tuple from GetSystemTimeAdjustmentPrecise the first time it applies a rate, then writes:

```text
desired_ticks = round(increment / (1 + requested_ppm / 1,000,000))
effective_ppm = (increment / desired_ticks - 1) * 1,000,000
```

A positive requested ppm therefore produces a smaller tick value and a faster clock. The UI displays effective_ppm from the rounded written value, not merely the requested value.

### Restore and reset

The original adjustment, increment, and disabled flag are captured on the first rate application. On STOP, GPSDO disconnect, new START, window close, or a change to rate mode, time constant, or maximum slew, the client enables SE_SYSTEMTIME_NAME, attempts to write the original adjustment and original disabled flag, then resets the controller, active flag, and displayed ppm. Changes to the pulse window reset filters. A failed restore leaves the captured state intact so a later attempt can retry.

## Graphs and diagnostics

The GPS details window (experimental build) combines the NTP server 1 comparison with the GPSDO pulse line and shows receiver accuracy, frequency, clock bias, pulse calibration, rate steering, and satellites. The comparison line is NTP server 1 offset versus the GPSDO offset; it is not a consensus-versus-GPSDO comparison. The GPS-only status panel and metric labels switch units when a run has no NTP servers.

The following receiver values appear for diagnostics and are not host accuracy claims: tAcc, qErr, NAV-CLOCK bias/drift, receiver frequency accuracy, PDOP, satellite C/N0, and RAIM. See [Security and accuracy](Security-and-Accuracy.md) for why USB timing limits the result.

## Tests

tests/gpsdo_tests.cpp decodes a captured timestamp payload and checks the 18 s conversion, UTC time base, missing UTC, qErr validity, median filtering, and device configuration/PLL math. tests/clock_steer_tests.cpp exercises the PI controller, deadband, step threshold, clamps, integrator hold on long gaps, and reciprocal tick conversion with a zero-clock-write guarantee.
