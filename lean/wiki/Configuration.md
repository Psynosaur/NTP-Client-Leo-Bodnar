# Configuration

The GUI remembers its settings and per-device GPSDO pulse-latency calibration in one INI file. The source of defaults and validation is src/gui.cpp (load_saved_settings, load_ntp_filter_settings, save functions, and the dialogs).

## File location and precedence

```text
Default:    %APPDATA%\NtpClient\gpsdo-calibration.ini
Override:   %NTPCLIENT_CONFIG_DIR%\gpsdo-calibration.ini
Legacy:     gpsdo-calibration.ini beside the executable, copied once only if the AppData file is absent
```

- NTPCLIENT_CONFIG_DIR replaces the AppData directory and disables legacy migration. It is intended for isolated tests and portable configuration.
- If the AppData file already exists, it wins over a beside-the-EXE file. The legacy file is left untouched as a rollback copy.
- A file without a positive [General] Version is treated as absent, and defaults load. The current version key value is 1.
- The GUI command-line switches override remembered values for that run. Server/interval values supplied on that override are not written back. The headless CLI does not read this GUI INI file for its sync loop.
- Settings and calibration survive rebuilding or moving the executable. Delete the INI to forget all settings, chart visibility, and per-serial calibrations.
- With no saved file, Auto-sync starts checked when the process is already elevated, as described in the README. CLI flags can override that for the GUI run.

## [General] — servers and run choices

| Key | Default | Valid values / notes |
| --- | --- | --- |
| Version | none | Must be present and greater than 0 for the file to load; written as 1 |
| Server | 192.168.1.127 | Primary NTP server. Blank is saved as __EMPTY__ when intentionally empty. A missing key on an old file defaults to 192.168.1.127. |
| Server2, Server3, Server4, Server5 | empty | Extra references. Rows must be filled in order with no gap; loading stops at the first empty or malformed slot. Unique case-insensitively; hostname or IPv4/IPv6. |
| IntervalMs | 2000 | Primary interval, 50 to 86,400,000 ms. Invalid text falls back to 2000 on load. |
| Interval2Ms through Interval5Ms | 60000 | Each extra server's interval, 50 to 86,400,000 ms. Missing or invalid extra interval defaults to 60000. |
| AutoSyncClock | follows elevation if absent | 0 or 1; controls automatic clock setting. |
| UseGpsdoPulse | 0 | Experimental build only. 0 or 1; a remembered choice, applied only when Auto-sync and a connected Mini make GPSDO sync active. |

The primary server field on the main window is read-only when more than one reference exists; edit the ordered list in **Settings > NTP servers...**. The primary interval on the main window follows IntervalMs. The server dialog maintains per-server intervals and keeps its live table open during a run, though address and interval edits are locked while running.

## [SyncSettings] — target, GPSDO steering, NTP sync

| Key | Default | Range / effect |
| --- | --- | --- |
| TargetOffsetMs | 0 | −1000 to 1000 ms. Desired NTP−PC (or GPSDO−PC) offset; positive means the PC should be behind the reference. Subtracted from both steering paths' corrections. |
| NtpSyncDeadbandMs | 0.25 | 0 to 100 ms. Minimum absolute NTP correction after the first sync; applies to consensus or primary-standby corrections. |
| NtpMedianSamples | 3 | 1 to 15. Primary-only standby median sample count (not consensus voting). |
| GpsdoDeadbandMs | 0.5 | 0 to 100 ms. Gates the proportional PI term and direct-step threshold; inside it the integrator is held and the learned rate continues. |
| GpsdoStepThresholdMs | 25 | 1 to 1000 ms. Absolute correction at or above this requests one direct SetSystemTime step in smooth mode. |
| GpsdoPulseFreshMs | 2000 | 100 to 60000 ms. Maximum TIM-TP receipt age for charts, steering, and calibration. |
| GpsdoFilterWindow | 15 | 3 to 64 pulses. Median window for pulse steering and the display/calibration filter. |
| GpsdoCalibrationWindow | 15 | 3 to 64 observations. Calibration median window. |
| GpsdoCalibrationMinSamples | 5 | 2 to the calibration window. Minimum observations before a learned latency is valid. |
| AutoCalibratePulseLatency | 1 | 0 disables NTP learning and makes ManualPulseLatencyMs valid and active. 1 reloads per-serial calibration when re-enabled. |
| ManualPulseLatencyMs | 0 | 0 to 50 ms. Used when AutoCalibratePulseLatency is 0. |
| RateSteering | 1 | 0 selects the original direct-step GPSDO mode; 1 uses precise PI rate steering when the API is available. |
| RateTimeConstantSec | 90 | 10 to 600 s. PI phase time constant; integral time is 4 × Tc. |
| RateMaxSlewPpm | 100 | 1 to 1000 ppm. Clamp on the PI integral and final adjustment. |
| ChartWindowSeconds | 600 | 10 to 3600 s. GPS detail chart time window. Not a steering setting. |
| ComparisonAxisMinMs, ComparisonAxisMaxMs | blank | Both must form a valid pair within −1000 to 1000 ms with high − low at least 0.001 ms. Fixed comparison-chart Y limits override pin and auto scale. |

## [NtpFilters] — sample interpretation and consensus

Defaults are normalized and clamped on load. The same values are edited through **Settings > NTP filters...**, except the two consensus keys, which are INI-tunable.

| Key | Default | Range / effect |
| --- | --- | --- |
| HistorySamples | 200 | 20 to 2000 primary points kept for the main chart and Delta average |
| JitterWindowSamples | 100 | 2 to 2000 accepted delay differences for GUI jitter |
| DeltaAverageTrimCount | 1 | 0 to 20 values dropped from each end of Delta avg after the minimum count; clamped so 2 × trim + 1 fits the history |
| DeltaAverageTrimMinSamples | 5 | Minimum accepted samples before trimming; raised if needed to 2 × trim + 1; not above history |
| DelayWindowSamples | 15 | 2 to 64. Primary display delay gate and extra-reference display gate window |
| DelayWarmupSamples | 4 | 0 to window − 1. Early-limit warm-up replies |
| DelayEarlyLimitMs | 10 | 0 to 100000 ms. Warm-up display delay limit |
| DelayMinimumLimitMs | 5 | 0 to 100000 ms. Minimum median-adaptive display delay limit |
| DelayMedianMultiplier | 4 | 0.001 to 1000 multiplier on median delay |
| OffsetWindowSamples | 5 | 2 to 64. Primary offset-gate window |
| OffsetWarmupSamples | 1 | 1 to window − 1. Adjacent-offset warm-up |
| OffsetEarlyLimitMs | 100 | 0 to 100000 ms. Warm-up offset difference limit |
| OffsetMinimumLimitMs | 100 | 0 to 100000 ms. Minimum MAD-adaptive offset limit |
| OffsetMadMultiplier | 8 | 0.001 to 1000 multiplier on median absolute deviation |
| SyncDelayWindowSamples | 15 | 2 to 64. Primary clock-sync delay gate and primary consensus slot gate |
| SyncDelayWarmupSamples | 4 | 0 to window − 1 |
| SyncDelayEarlyLimitMs | 10 | 0 to 100000 ms. Warm-up sync delay limit |
| SyncDelayMinimumLimitMs | 4 | 0 to 100000 ms. Minimum median-adaptive sync delay limit |
| SyncDelayMedianMultiplier | 3 | 0.001 to 1000 multiplier on median delay |
| SyncMinIntervalMs | 1000 | 100 to 60000 ms. Minimum time between successful NTP clock writes |
| QueryTimeoutMs | 3000 | 200 to 60000 ms per query attempt/timeout budget |
| ConsensusMinSources | 3 | 2 to 5 fresh usable sources needed before consensus is attempted |
| ConsensusStratumAllowanceMs | 2.0 | 0 to 1000 ms error-radius allowance per stratum hop above stratum 1 |

The consensus error radius is further clamped to the code defaults min_lambda_ms = 0.5 ms and max_lambda_ms = 1000 ms; those two are not INI keys in this tree.

Changing and confirming NTP filter settings clears in-memory NTP history and reference tables so the new interpretation starts clean. A filter-generation change in the worker also clears consensus slots, primary offset buffer, and successful-sync state.

## Per-device section

The GPSDO pulse-latency calibration is stored under the detected device's serial, for example:

```ini
[ACBF7D2241]
pulse_latency_ms=2.6123
```

The value is in milliseconds and is validated to 0 to 50 ms when loaded. The serial is the device's printed USB string; for firmware 1.20 composite devices, the USB ancestor chain can supply the genuine serial when the interface string is generated or blank. Moving to a different serial reloads calibration for that serial.

## Other sections

| Section / key | Purpose |
| --- | --- |
| [ChartVisibility] MainHidden, ComparisonHidden, AccuracyHidden, FrequencyHidden, SatelliteHidden | Per-chart hidden-series bit masks; invalid masks are ignored, series bits beyond the chart count are masked off. Deleting them restores visible series. |
| [NmeaSettings] PortName | Last connected NMEA COM port name, used to preselect that port when the NMEA window opens. The GUI connects only when the user clicks Connect on the selected COM port; it also tags Mini interfaces in the dropdown. |

## Dialog boundaries

- **Settings > NTP servers...** edits up to five ordered rows and per-server intervals. Names are trimmed; empty interior rows, duplicates, overlong names, embedded whitespace, or surplus entries are rejected.
- **GPS stats & charts -> Sync settings...** validates all [SyncSettings] fields. Changing pulse filter window resets pulse filters; changing calibration window or minimum clears calibration samples and reloads stored calibration; changing rate mode, time constant, or maximum slew restores/reset the active rate loop; toggling auto calibration switches between manual and stored values.
- **Settings > NTP filters...** validates all filter fields; clicking Cancel changes nothing; OK clears histories if anything changed.
- **Settings > GPSDO device settings...** (experimental, only while connected) reads/writes the device feature report, verifies changes by readback, and can save/restore a plain-text backup. Timecode write fields remain read-only pending identification of the device write command.

See [Troubleshooting](Troubleshooting.md) for why a saved choice may not take effect in a particular run, and [Security and accuracy](Security-and-Accuracy.md) for trust limits.
