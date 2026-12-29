# NTP Client - lean native Win32 build

A small native C++ replacement for the LabWindows/CVI GUI in
[parezj/NTP-Client](https://github.com/parezj/NTP-Client). It talks NTPv4 directly
over UDP/123 and needs no NI/CVI runtime, .NET, Java, installer, or extra DLLs.
The GUI is plain Win32 + GDI + Winsock (the experimental build adds HID + serial); the executables are statically linked.

**v1.6.0** adds RFC 5905-style multi-reference consensus. Every fresh reference proposes a correctness interval
(offset plus/minus an error bound, from half the round-trip delay, jitter, and a per-hop stratum allowance); a Marzullo-style
majority intersection rejects falsetickers, and the surviving truechimers are combined with weights proportional to
1/lambda. With three or more fresh references that single combined offset steers the clock; with fewer, the primary
keeps leading alone (consensus standby). If the fresh references disagree with no majority, no correction is applied
until they agree again, exactly as RFC 5905 requires. The NTP servers dialog shows the live consensus verdict and
marks excluded references `no consensus`.

**v1.5.8** splits the build in two. `NtpClient.exe` and `ntpclient-cli.exe` are the
standard multi-reference NTP-only build and contain no Leo Bodnar / GPSDO / NMEA code.
`NtpClient-LeoExperimental.exe` and `ntpclient-cli-LeoExperimental.exe` add the
experimental Leo Bodnar Mini GPSDO and NMEA support. In the experimental GUI the
GPSDO panel, its buttons and **Settings > GPSDO device settings...** appear only while
a Mini is actually connected; the GPSDO rows of **Sync settings...** stay visible but
are disabled while it is absent. **v1.5.7** adds **Settings > GPSDO device settings...**: read and write the Leo Bodnar
**v1.5.7** adds **Settings > GPSDO device settings...**: read and write the Leo Bodnar
Mini's feature-report configuration. Output frequency comes from an exact PLL divider
solver with the N3/N2_HS/N2_LS/N1_HS/NC1_LS/NC2_LS dividers, bandwidth and skew editable
by hand; GPS reference frequency, drive strength (8-32 mA), output enable and LED blink
are direct controls. The timecode group (enable, 24/25/30 FPS, UTC-11:45...+12:00)
is read-only until the device's timecode write command is identified. Apply is explicit
and verified by readback; Save/Restore backup writes a plain-text snapshot into the
settings directory. **v1.5.6** adds the **NMEA 0183 stats** monitor for the Leo Bodnar Mini's
firmware v1.20 USB CDC serial interface: strict sentence validation, UTC/fix
statistics, sentence counters and RMC receive-timing statistics. It is read-only
and never steers or calibrates the clock. This release also keeps the printed
USB serial as the calibration key after v1.20 turns the Mini into a composite
device, and moves the settings/calibration INI to
`%APPDATA%\NtpClient\gpsdo-calibration.ini` with a one-time migration from the old
beside-the-EXE file. **v1.5.5** adds up to five NTP references: server 1 is the primary clock-sync
reference, and up to four extra servers are comparison-only. Open
**Settings > NTP servers...** from the main window's menu to configure the ordered
list and **each server's own poll interval**. The live dialog shows per-reference
status, delay/offset-screened offset and delay, offset difference from server 1,
and the spread across usable references. **v1.5.4** makes every chart legend a clickable checkbox: hide/show each line or
satellite bar series independently, with hidden series removed from that chart's
automatic scale; visibility is remembered. It also gates NTP replies whose delay is
far above their recent baseline out of the readings and chart, and recomputes Delta
average and jitter from accepted replies only. **v1.5.3** adds a configurable GPS chart time window (10-3600 s, default 600 s) so
the charts show and auto-scale only the recent span, and replaces the GPSDO pulse
filter's best-of-N maximum with a median-of-N filter. The old max-hold produced a
cyclic hold/drop trace from the best arrival; the median keeps the late-USB-reply
rejection while smoothing the trace and steering input. **v1.5.2** corrects the
precise clock-rate sign: the raw Windows adjustment is reciprocal to clock speed,
so the controller now lowers it to speed up and displays the actual effective ppm.
STOP/close/restore also enable the same privilege now. **v1.5.1** added explicit
`SE_SYSTEMTIME_NAME` activation before clock calls. **v1.5.0** added smooth GPSDO
clock-rate steering (PI loop via `SetSystemTimeAdjustmentPrecise`), with the
previous direct-step path still available.

## Run

Two GUI executables are built:

- `dist/NtpClient.exe` - the standard multi-reference NTP client with no Leo Bodnar code or UI.
- `dist/NtpClient-LeoExperimental.exe` - adds the experimental Leo Bodnar Mini GPSDO/NMEA features.

Defaults are server `192.168.1.127`, interval 2000 ms, and Auto-sync clock checked when
the process is already elevated.

- **START / STOP** starts or stops the selected run (NTP, GPSDO, or both). Inputs and
  sync choices are locked while running.
- **Auto-sync clock** sets the Windows UTC clock. With the GPSDO checkbox off this
  uses a delay-screened median of the configured NTP median samples (one correction per
  configured minimum interval at most), rejecting high-RTT outliers. Windows requires an elevated (Run as
  administrator) process for setting the clock. When started normally the client still
  monitors and charts replies; ticking sync without elevation shows `Admin rights
  needed` while the metrics remain valid.
- **Use GPSDO time pulse** routes clock syncing through the connected Leo Bodnar Mini
  GPSDO (see below) instead of NTP. It must be ticked together with Auto-sync clock.
  **Primary NTP server is then optional:** leave it blank for a GPSDO-only run, or fill it
  in to additionally query NTP for the comparison charts. With the field filled,
  NTP is queried and charted while the NTP worker skips setting the clock.
- **Primary NTP server (optional):** a blank field is accepted only when both GPSDO sync
  checkboxes are selected. Without the GPSDO, a server is still required. With more
  than one reference configured this field is read-only; edit the list in
  **Settings > NTP servers...**.
- **Primary interval [ms]:** the poll interval for server 1 (50..86400000 ms). Each
  additional server has its own interval in the server list dialog.
- **Settings > NTP servers...:** configures up to five ordered references. With three or
  more fresh references the clock follows the majority consensus combination (see
  **Multiple NTP references** below); below that, server 1 leads alone. The dialog stays
  open for live comparison while a run is active (the address and interval fields are
  then locked).
- **GPS stats & charts** opens a live details window (see the GPSDO section below).
  In a GPSDO-only run it opens automatically, the main metrics panel switches to
  GPSDO units, and the main NTP chart says that NTP queries are off.
- **Settings > NTP filters...:** edits every NTP history, jitter, delay-gate,
  offset-gate, average-trim, clock-sync gate, sync-interval, and query-timeout value.
- The main NTP graph keeps the configured history window (default 200 samples), auto-scales to the data, and uses
  the original colors: green = Delta, yellow = Delta avg, red = Jitter.
- The local time display is live, independent of the polling interval.
- **NMEA stats...** opens the NMEA 0183 statistics window for the Mini's
  firmware v1.20+ virtual serial port. See **NMEA 0183 statistics** below.
- **Leo Bodnar Mini (experimental build only):** the GPSDO panel, the GPS stats &
  charts and NMEA stats buttons, and **Settings > GPSDO device settings...** appear
  only while a Mini is connected. Without a Mini the GPSDO rows of **Sync settings...**
  remain visible but disabled. The standard build has none of these.

Useful GUI switches:

```text
NtpClient.exe --server time.cloudflare.com --interval 1000 --nosync --autostart
NtpClient.exe --help
```

`--sync` / `--nosync` explicitly select the startup NTP sync state.
`--server` may be repeated up to five times; the first is the primary reference and
CLI-added extras default to a 60000 ms interval. `--interval` sets the primary
server's interval. Use **Settings > NTP servers...** to set each reference's own
interval and for saved live comparison.

## Multiple NTP references

The main window has a **Settings** menu with **NTP servers...** and
**Sync settings...**. Choose **NTP servers...** to edit up to five rows. Rows must
be filled from top to bottom without gaps; names are unique (case-insensitive) and
can be hostnames or IPv4/IPv6 addresses. Each populated row has its own
**Interval [ms]** from 50 to 86400000 ms. Rows added beyond the first default to
60000 ms, so an Internet reference is not polled at the primary LAN cadence.

The dialog's live columns show each server's latest status, completed poll count,
last usable **Offset** and **Delay** in ms, **Offset - #1** (the same offset minus
the primary's latest usable offset), the spread between the minimum and maximum
latest usable offsets across the active references, and the consensus verdict line.
`outlier ignored` means that a reply failed its delay gate (or, for the primary, its
offset gate) and did not replace its last usable value; the earlier value remains
visible for comparison. `no consensus` means the reference's latest sample fell
outside the majority overlap, so it is treated as a falseticker for this round and
cannot steer the clock. Every reference feeds the consensus, but only the combined
truechimer offset (or server 1 in consensus standby) ever changes the Windows clock;
the main chart and pulse calibration still follow server 1 alone.
When consensus is active the NTP sync deadband and minimum-interval settings apply to
the combined correction; the median-sample setting applies to the server-1 fallback.
The server rows, interval fields, and comparison column headers have tooltips that
explain these roles and values in place; an `outlier ignored` status is described on
the Status header.

Consensus works as follows (RFC 5905-style, in `src/ntp_consensus.cpp`). Each reference
whose latest delay-gated sample is fresh (at least two of its own poll cycles, capped at
ten minutes) proposes a correctness interval of offset plus/minus an error bound: half the
round-trip delay, plus jitter, plus a 2 ms allowance per stratum hop. A Marzullo-style sweep
finds the region covered by the most references; a reference outside that region is a
falseticker and is excluded. A majority (floor(n/2)+1) must agree, and the surviving
truechimers are combined with weights proportional to 1/error bound, so closer, cleaner
references dominate the single combined offset that steers the clock. Three or more fresh
references are required for consensus; below that the primary leads alone (consensus
standby). With no majority, no correction is applied until the references agree again.
`ConsensusMinSources` and `ConsensusStratumAllowanceMs` in `[NtpFilters]` tune the minimum
and the per-hop allowance.

The scheduler keeps a separate due time per server. A slow server or a 60 s Internet
interval cannot make the primary or a faster reference poll more often. The primary
still follows the main window's **Primary interval [ms]** field. On START all
configured references are sampled once so they appear immediately; each then follows
its own interval. The comparison dialog can be opened while running to watch the
live table without stopping the clock loop.

Per-server settings are saved in the per-user config file (see **Settings file** below) under `[General]`:
`Server` and `Server2`..`Server5`, and `IntervalMs` and `Interval2Ms`..`Interval5Ms`.
The old single-server `Server` and `IntervalMs` keys remain the primary server's
settings, so existing configuration files load unchanged. Extra rows without a
saved interval default to 60000 ms.

## USB GPSDO time pulse (Leo Bodnar Mini)

The GPSDO panel appears at the bottom of the window and auto-detects the connected
**Leo Bodnar Mini GPS Reference Clock** (LBE-1419, USB `1DD2:2211`; tested with serial
`ACBF7D2241`, firmware 1.17 and 1.20, 10.000 MHz output). The reader is native HID via
Windows `hid.dll`/SetupAPI; no libusb, vendor runtime, or config application is needed.

The panel shows the product, USB serial, firmware, PLL state, GPS fix and satellite
count, decoded output frequency, the next UBX `TIM-TP` pulse in UTC, its quantization
error (`qErr`), and the receiver's reported time accuracy (`tAcc`). It retries every
1.5 s if the device is unplugged and can reconnect while the client is running.

To use it as the clock source: tick **Auto-sync clock**, tick **Use GPSDO time pulse**,
then **START** (run elevated to allow Windows to set the clock). The monitor:

- enables the Mini's documented volatile NAV stream and polls UBX `TIM-TP` via the
  HID pass-through; it does not program the 10 MHz output or any persisted setting;
- reads `NAV-PVT`, `NAV-CLOCK`, `NAV-SAT` and `TIM-TP`, validates UBX checksums,
  and converts GNSS week/TOW to UTC using the current 18 s GPS-UTC offset;
- filters pulse observations (median of a rolling group of 15), which rejects late USB
  replies and avoids the cyclic max-hold sawtooth. In the default smooth mode it then adjusts the Windows clock rate with
  `SetSystemTimeAdjustmentPrecise` instead of repeatedly stepping the phase; direct
  `SetSystemTime(UTC)` stepping remains available in the sync settings;
- learns the residual pulse-delivery latency from concurrent low-RTT NTP samples; the
  median latency is cached per device serial in the per-user config file. With that calibration the GPSDO pulse path targets ±1 ms against the
  LAN NTP reference; without it the path stays uncalibrated and can be several ms off;
- never counts a receiver-side accuracy figure as host accuracy.

**Rate-steering note:** the default GPSDO loop is a slow PI controller. It takes the
median-of-window pulse offset once per window, adds the learned latency and subtracts the
target, then closes the phase error with a configurable time constant (default 90 s).
Its integral term learns the PC oscillator's rate error and is bounded by the maximum
adjustment (default 100 ppm). The integral time is four times the phase time constant.
The precise Windows adjustment is a ticks-per-second value: raising it slows the clock.
The controller therefore writes `increment / (1 + ppm / 1e6)` for a requested speed
change and displays the actual effective ppm. (A positive requested ppm means faster.)
Inside the phase deadband the learned rate keeps running; the proportional nudge is
gated to zero. Errors of 25 ms or more still request one direct step so acquisition does
not take minutes. The controller restores the adjustment captured at takeover on
STOP, disconnect, close, and settings changes. If the precise API is unavailable the
GPSDO path falls back to direct steps. Do not leave another clock-rate controller,
such as the Windows Time service, running at the same time. Each clock-sync call
explicitly enables `SE_SYSTEMTIME_NAME` for the call and restores the previous token
state; running elevated alone does not enable that privilege.

**Accuracy note:** this Mini's USB HID interface does not expose a hardware 1PPS edge
to the PC. `TIM-TP` carries the next pulse epoch over USB and its reply arrives a few
milliseconds after that pulse, so raw pulse offsets include USB/scheduler latency. The
client filters that arrival stream and uses NTP comparison samples to calibrate the
stable latency component. After five clean NTP samples the details window shows
`pulse cal` (for example about 2.6 ms) and the calibrated GPSDO offset. Rate steering
removes the old repeated 1 ms phase sawtooth from the clock, but accuracy is still
limited by USB delivery and NTP calibration. A ±1 ms target is practical on this LAN;
it is not a hard real-time guarantee because a scheduling stall can still delay a pulse
reply. For sub-ms traceable timing, feed a real PPS into a hardware capture input.
`tAcc` and `qErr` describe the receiver's pulse internally.

To calibrate from a fresh install, run with both **Use GPSDO time pulse** and a
filled NTP Server for a few seconds (Auto-sync may be off). The learned latency is
saved, so later GPSDO-only runs use the same correction after the device serial is
detected. Delete the per-user config file to forget it.


## NMEA 0183 statistics (Mini firmware v1.20+)

Firmware **v1.20** adds a USB CDC serial interface to the Mini alongside the HID
interface. While the NMEA stats window is open, the monitor auto-detects the serial-class interface belonging to
the Leo Bodnar Mini (`VID_1DD2`, `PID_2211`) and opens it; it does not
guess an unrelated COM port. Closing the window stops the reader and releases the
COM port so another NMEA application can use it. The HID reader remains independent.
The older specialised LTC/v1.18 image and the original firmware do not expose this port.

Click **NMEA stats...** at the bottom of the main window to see the latest values:

- the selected GNSS talker, COM port, last-sentence age and live/reconnecting state;
- RMC status and navigation mode, UTC date/time from RMC;
- GGA fix quality, satellites used, HDOP, latitude/longitude, altitude MSL and
  geoid separation;
- latest and median receipt timing (`RMC timestamp - PC at receipt`, up to 15
  samples), which is an arrival estimate rather than a clock correction; and
- accepted sentence counts by type, checksum failures, malformed frames, ignored
  talkers and semantically invalid data.

Validation follows the NMEA 0183 sentence rules relevant to a safe timing display:

- ASCII `$...*hh<CR><LF>` framing is limited to 82 bytes including the delimiters;
  checksum failures and framing errors are counted separately. A new `$` and the
  length limit prevent a bad sentence from being used as a prefix of the next one.
- The address is split into talker and formatter. `GP`, `GL`, `GA`, `GB`, `GI`, `GQ`
  and `GN` are accepted; other talkers are counted and ignored. The parser does not
  assume `$GP` and never combines data from two selected talkers.
- RMC requires a valid UTC time and date, status `A`, a valid mode indicator when
  present (`A`, `D`, `F`, `P` or `R`; older sentences without the mode field use
  status), a non-`V` navigation status, and valid NMEA degree/minute coordinates.
  Impossible dates, values at 60 minutes and a leap second `60` are rejected rather
  than rolled over. RMC's two-digit year uses the 1980..2079 pivot.
- GGA has UTC time-of-day but **no date**. It requires valid coordinates and fix
  quality 1..5; quality 0 and the estimated/manual/simulator values 6..8 are marked
  invalid. GGA rows are displayed as matched only when the same talker and UTC second
  match the current RMC. GGA is never used to invent a date.
- The decoder understands ZDA (UTC time plus four-digit date) and counts it, but RMC
  is the UTC source in this build because ZDA has no fix-validity field and the
  observed Mini v1.20 stream sends RMC and GGA, not ZDA.
- A talker is replaced only after three seconds without usable RMC/GGA data, so a
  second talker cannot silently overwrite a live fix. RMC and GGA validity expire
  independently after three seconds without that sentence type, even when VTG/GSA/GSV
  sentences keep arriving. Missing/invalid sentences or three seconds without a
  complete sentence also clear the validity flags.

The Mini does not provide a 1PPS signal on this serial port, and NMEA sentence
arrival is not a hardware timestamp. The measured RMC receive offset is shown for
diagnostics only: it includes USB and Windows delivery latency and has no `tAcc`,
`qErr` or pulse epoch like UBX TIM-TP. **NMEA monitoring never sets the clock,
never feeds the GPSDO pulse calibration, and never replaces NTP or UBX sync.** The
existing UBX HID / TIM-TP path remains the GPS timing and steering source.

`ntpclient-cli.exe --nmea --count 5` prints one read-only line per valid RMC from
the same monitor and is useful for checking the serial stream without the GUI.
On a v1.20 Mini the printed USB serial (for example `ACBF7D2241`) is recovered from
the USB ancestor chain, so the existing `[ACBF7D2241]` pulse-latency calibration
still applies after the firmware update.

## GPS stats and charts (optional, on demand)

The **GPS stats & charts** button opens a second live window. It is an optional
on-demand feature; the normal NTP client is unchanged when no GPSDO is attached.
The window updates every 250 ms from the same UBX stream.

Stats shown:

- device/product/serial/firmware, PLL lock, GPS lock, signal-loss count, fix type,
  satellites used/tracked/in view, PDOP, and TIM-TP RAIM state;
- UBX `NAV-PVT` UTC, latitude/longitude, altitude MSL, hAcc, vAcc, speed, heading,
  and speed accuracy;
- receiver `tAcc` and `fAcc` in ppb, TIM-TP `qErr`, `NAV-CLOCK` bias, drift and
  clock time accuracy, pulse offset versus host clock;
- output frequency and drive, plus the live `NAV-SAT` C/N0 bar view (green = used,
  cyan = tracked but not used).

Charts shown:

- **NTP offset vs GPSDO offset vs NTP - GPSDO** over the selected GPS chart window
  (default 600 s, configurable 10-3600 s) with measured timestamps. Without NTP
  queries the GPSDO line still draws and the window notes that
  NTP is off; fill NTP Server to add the comparison lines;
- **GPS time accuracy [ns]**: `tAcc` and pulse `qErr`;
- **Receiver frequency [ppb]**: `fAcc` and clock drift;
- **Satellites - C/N0 [dB-Hz]** bars from `NAV-SAT`.

**The comparison chart shares one y-axis and one zero baseline across all visible
series.** The scale pools the min/max of whichever series are shown, so ticking a
single legend entry gives that series the full resolution of the axis - the way to
inspect the NTP offset's wiggles - while two or three visible series are compared on
the same yardstick instead of against three separate scales. The time accuracy and
receiver frequency charts keep one axis per series, with tick values drawn in that
line's color, which is what lets the sub-ppb `fAcc` line remain readable while clock
drift is around -1000 ppb and `tAcc` readable next to the larger pulse `qErr` range.
The unit for each series is in its legend label. Every axis uses nice 1/2/2.5/5 steps
with up to ten ticks, always includes zero, and marks zero with a grey dashed
baseline line.

Each line chart carries a **pin Y** button at the right end of its legend row:
clicking it freezes the current scale - the min/max of the points in the selected
window - so incoming samples never rescale the chart underneath you; click again
to release back to automatic ranging. The NTP vs GPSDO chart additionally accepts
fixed limits from **GPSDO & NTP sync settings -> Comparison chart Y min/max, ms**
(INI `[SyncSettings] ComparisonAxisMinMs` / `ComparisonAxisMaxMs`): a valid pair
outranks the pin and automatic scaling, snaps to nice ticks and always includes
zero; while it is active the button shows a disabled `Y fixed`. Hovering a chart shows a crosshair with a dot
and value tooltip (name, value, sample age) for every visible series; while idle, each
series' latest reading is tagged at the right edge, so a freshly opened window shows the
current values immediately.

The comparison chart plots delay-screened NTP samples and the configured GPSDO filter
window (median of 15 by default). A single late `TIM-TP` reply (a USB/scheduler
arrival stall of hundreds of milliseconds) no longer makes the pulse and difference
lines spike off the scale. Clock steering uses the same filtered pulse stream. The
old rolling maximum held the single best arrival until it left the window, producing
a cyclic sawtooth; the rolling median follows the typical arrival and removes that
hold/drop artefact.

GPS histories are retained **by time for up to 3600 s for both NTP and GPSDO**, not
by a fixed display size; a short-interval NTP run is capped at 100,000 samples for
memory safety. All three time-series detail charts use the same time window and the
same right edge (the newest sample). The window has a configurable length in seconds from 10
to 3600 (default 600); during startup it expands only to the available data. Each
series' y-axis is scaled from samples **inside that window only**, so old excursions
no longer flatten the recent trace. The GPS accuracy and frequency charts now place
samples by timestamp rather than by sample index as well. At the 200 ms GPS polling
rate, 600 s is about 3000 GPSDO points. The main-window NTP chart remains a
configured-history view (default 200 samples). Histories start fresh on each START, and live only in memory.
Closing the details window does not stop the run.

**Click any legend entry to hide or show that series.** Every chart uses the
same checkbox-style legend: main-chart Delta / Delta avg / Jitter, the three NTP
and GPSDO comparison lines, tAcc / qErr, freq accuracy / clock drift, and the
satellite used / tracked bars. A hidden series is dimmed, is not drawn, and is
excluded from its chart's automatic y-axis scale and tick labels. Visibility is
saved under `[ChartVisibility]` in the per-user config file (one hidden-bit mask
per chart) and survives a restart. Clearing the INI restores every series.

### Sync settings

Open **GPS stats & charts** and click **Sync settings...** at the bottom right. The dialog
exposes the GPSDO/NTP reference tuning:

- **Target offset (NTP - PC), ms** — the offset the clock should hold (default 0;
  positive means the PC is behind the reference). Applies to both steering paths;
- **GPSDO steering deadband, ms** — do not change the clock while the calibrated
  GPSDO error is smaller than this (default 0.5 ms). In rate mode it gates the
  proportional phase nudge while the learned rate adjustment keeps running;
- **GPSDO pulse filter window, samples** — median-of-N `TIM-TP` arrivals used for the
  chart and steering (default 15, allowed 3..64); increasing N smooths the pink GPSDO
  offset trace further and rejects a few more late USB replies;
- **GPSDO rate step threshold, ms** — phase errors at or above this value request one
  direct `SetSystemTime` step instead of rate steering (default 25, allowed 1..1000);
- **GPSDO pulse freshness, ms** — a `TIM-TP` arrival older than this is ignored for
  charts, steering, and calibration (default 2000, allowed 100..60000);
- **GPSDO latency calibration window / minimum samples** — median window and minimum
  observations for auto-learning pulse latency (defaults 15 and 5; window 3..64,
  minimum 2..window);
- **GPS chart window, seconds** — time span shown by the NTP-vs-GPSDO and GPS history
  charts (default 600, allowed 10..3600). It applies immediately and is remembered;
- **Smooth rate steering (recommended for GPSDO)** — on by default. Uses the PI
  controller and `SetSystemTimeAdjustmentPrecise`; turn it off for the original direct
  `SetSystemTime` phase steps;
- **Rate steering time constant, s** — phase correction time constant for smooth
  steering (default 90, allowed 10..600);
- **Maximum rate adjustment, ppm** — clamp on the smooth steering adjustment (default
  100, allowed 1..1000). This bounds both the learned integral and proportional trim;
- **NTP sync deadband, ms** — minimum median NTP correction (default 0.25 ms);
- **NTP median samples** — number of clean, delay-screened NTP replies used for the
  sync median (default 3, allowed 1..15);
- **Auto-learn pulse latency from NTP** / **Manual pulse latency, ms** — turn automatic
  NTP latency learning off and enter a fixed USB pulse-delivery latency when required.
  Manual mode uses the entered value, shows `pulse latency manual` in the stats
  window, and stops NTP learning.

Every label and field in this dialog has a tooltip describing its function, default,
limits where applicable, and effect on the clock or readings. Hover over it, or click
inside an input field, to show the help. The former fixed explanation block below the
fields has been replaced by these per-setting tooltips.

Apply with **OK**; values are validated and take effect on the next sample/window. Changing
the rate mode, time constant, or maximum slew safely restores and resets the active rate
loop. All main settings are remembered too: the ordered server list and each
server's interval, Auto-sync clock, and Use GPSDO time pulse. They are stored under
`[General]` and `[SyncSettings]` (plus the per-serial `[SERIAL]` pulse latency). If the
file is missing, the client starts with defaults and `Auto-sync clock` follows whether
the process is elevated. CLI switches override remembered values for that run. Deleting
the INI resets all remembered settings, chart-visibility toggles, and calibrations.

### NTP filter settings

Open **Settings > NTP filters...** for every value used to interpret, reject, or average
NTP samples. The defaults reproduce the original fixed behavior. Nothing here is a
hidden threshold: all values are editable, validated, and saved under `[NtpFilters]`.

- **History samples** (default 200, range 20..2000) - how many primary NTP samples are
  kept for the main chart and the Delta-average window.
- **Jitter window, samples** (default 100, range 2..2000) - how many accepted delay
  differences feed the GUI jitter value and the CLI's streaming jitter.
- **Delta avg trim each side** (default 1, range 0..20) and **Trim starts at samples**
  (default 5) - once at least the start count is available, Delta avg drops that many
  highest and lowest accepted Deltas before averaging. The start count must be at least
  `2 x trim + 1` and no larger than the history size.
- **Display delay gate** (defaults 15 samples, 4 warm-up, 10 ms early limit, 5 ms minimum
  limit, 4x median) - the primary and comparison-reference delay gate. During warm-up
  the limit is the early limit; afterwards it is `max(minimum, multiplier x median)`.
  Extra comparison references use a more permissive warm-up limit of
  `max(early limit, multiplier x lower median so far)` so 20-200 ms Internet paths can
  establish their baseline.
- **Offset gate** (defaults 5 samples, 1 warm-up, 100 ms early limit, 100 ms minimum,
  8x MAD) - compares the primary offset with the median of recent delay-clean replies.
  After warm-up the limit is `max(minimum, MAD multiplier x median absolute deviation)`;
  this rejects isolated ~1000 ms timestamp glitches while a sustained step is accepted
  once it dominates the window.
- **Clock-sync delay gate** (defaults 15 samples, 4 warm-up, 10 ms early limit, 4 ms
  minimum, 3x median) - the separate, stricter delay gate used before the NTP worker
  applies a clock correction. **NTP median samples** and **NTP sync deadband** remain in
  **Sync settings...**.
- **Clock-sync timing** - minimum interval between clock corrections (default 1000 ms,
  range 100..60000) and NTP query timeout (default 3000 ms, range 200..60000).

Every field has its own tooltip describing its function, default, range, and effect on
NTP filtering. Hover over a label or field, or click inside an input field, to show it.
The old defaults/ranges paragraph at the bottom of the dialog has been removed; the full
reference remains below.

Window sizes for the delay and offset gates are 2..64 samples; warm-up must be below
the window (offset warm-up at least 1). Limits are 0..100000 ms and multipliers are
0.001..1000. **OK** validates all fields, saves `[NtpFilters]`, and clears the in-memory
NTP history and reference tables when any value changed so the new interpretation starts
clean. With **Cancel**, nothing changes.

### Settings file

The settings and calibrations live in the per-user roaming profile:

```text
%APPDATA%\NtpClient\gpsdo-calibration.ini
```

This is `C:\Users\<you>\AppData\Roaming\NtpClient\gpsdo-calibration.ini` in a normal
Windows profile. The same file is used after moving or rebuilding the executable,
so calibration and server settings no longer live next to the EXE. On the first
start after upgrading, if this file does not exist and a legacy
`gpsdo-calibration.ini` is beside the executable, it is copied once to AppData;
the old file is left untouched as a rollback backup. If the AppData file already
exists it always wins.

For isolated tests (or a portable configuration), set the
`NTPCLIENT_CONFIG_DIR` environment variable before launching the client. It
replaces the AppData directory with the given directory, using
`<that directory>\gpsdo-calibration.ini`, and disables legacy migration. The GUI
smoke scripts use this override so they never touch the real per-user settings.
When `NTPCLIENT_CONFIG_DIR` is unset, normal operation uses the AppData path.

## Headless CLI

`dist/ntpclient-cli.exe` is the NTP-only CLI. `dist/ntpclient-cli-LeoExperimental.exe`
is the experimental build that also has `--gpsdo` and `--nmea`. Neither changes the
clock unless `--sync` is supplied in NTP mode.

```text
ntpclient-cli.exe --server 192.168.1.127
ntpclient-cli.exe --server pool.ntp.org --count 5 --interval 1000
ntpclient-cli.exe --server 192.168.1.127 --sync    (run as administrator)
ntpclient-cli-LeoExperimental.exe --gpsdo --count 3  (Leo Bodnar Mini diagnostics)
ntpclient-cli-LeoExperimental.exe --nmea --count 5   (Mini v1.20+ NMEA statistics)
ntpclient-cli.exe --server 192.168.1.127 --count 10 --jitter-window 200
```

NTP output is one line per sample: local date/time, offset, delay, jitter, legacy
delta, and stratum. `--jitter-window` selects the streaming jitter sample window
(default 100, allowed 2..2000). `--gpsdo` prints the detected device then the next UBX `TIM-TP`
pulse line(s): UTC, qErr, tAcc, fix and satellite count. `--nmea` prints one line per
valid RMC: port, talker, RMC status/mode, UTC, receipt offset, accepted sentence
count and checksum errors. In GPSDO/NMEA mode `--timeout` is the device-discovery
wait; `--sync` is NTP-only. Exit codes: 0 success, 1 error,
2 bad arguments, 3 clock set failed, 130 cancelled.

## Metrics and compatibility

The NTP protocol math and UI definitions follow the original client:

- `offset` is the true NTP clock offset: add it to the local clock.
- `delay` is network round-trip time minus server processing time. It uses the
  monotonic performance counter, so local clock adjustments do not distort it.
- `jitter`, as shown by the GUI and its chart, is the mean absolute change between
  consecutive **accepted** delay samples over the configured jitter window (default 100;
  0 until two are available). The CLI prints its streaming value over the window
  selected by `--jitter-window` (default 100).
- `delta` is the original client's graph/display value: `offset + delay`.
  Clock correction uses `offset` only.

**NTP delay gate (GUI readings and charts).** One reply that is queued or delayed
by a scheduler for 100+ ms makes NTP's offset and delay errors jump together; the
legacy `delta = offset + delay` therefore jumps too. The GUI rejects that reply when
its delay exceeds the configured display delay gate: the early limit during the
warm-up count, then `max(minimum limit, median multiplier x median delay)` over the
configured window. Defaults are a 15-sample window, 4 warm-up samples, 10 ms early
limit, 5 ms minimum limit, and 4x median. Rejected replies are not plotted and do not
update Delay / Offset / Jitter / Delta, the Delta average, or the Jitter window. The
detail line says `delayed reply ignored`. The separate **clock-sync delay gate** uses
the same formula with its own values (default 15 / 4 / 10 ms / 4 ms / 3x) before the
NTP worker corrects the clock. The CLI still reports every raw reply so the underlying
delays remain diagnosable. This is why the GUI can stay near sub-millisecond LAN delay
even when raw samples saw occasional ~100-170 ms stalls.

**NTP offset gate (GUI readings and charts).** A server timestamp glitch or one-second
clock discontinuity can move the offset by ~1000 ms while the measured delay stays
normal, so the delay gate alone cannot catch it. The primary's offset is also compared
with recent delay-clean replies using the configured offset gate: warm-up compares
adjacent offsets within the early limit, then the limit is
`max(minimum limit, MAD multiplier x median absolute deviation)` over the configured
window. Defaults are 5 samples, 1 warm-up sample, 100 ms early limit, 100 ms minimum,
and 8x MAD. A single jump is rejected and the detail line says
`clock-step outlier ignored`. A genuine, sustained step becomes the window majority
after a few polls and is accepted. Rejected replies are not plotted and do not update
Delta, the Delta average, or Jitter. Delta avg is a trimmed mean configured by
**Delta avg trim each side** and **Trim starts at samples** (defaults: drop one highest
and one lowest accepted value once at least five usable samples exist), so one error
that slips past the gates cannot bias it for the life of the configured history window
(default 200 samples).

Each comparison reference runs its own delay gate over its own replies using the same
configured display delay gate. During warm-up the extra references use
`max(early limit, multiplier x lower median so far)` instead of the primary's fixed
early limit, so a legitimate 20-200 ms Internet path can build its baseline; afterwards
the normal median-adaptive rule applies. A reference's last usable Offset and Delay
stay visible while a later reply is ignored; its status changes to `outlier ignored`,
its poll count still increments, and it is excluded from that latest reply's
comparison update.

The replacement adds a standards-shaped request (including T1 in the transmit
field), resolves both hostnames and addresses, validates mode/version/originate
timestamp/stratum/Kiss-o'-Death replies, uses `GetSystemTimePreciseAsFileTime`
when available, and sets the UTC clock with `SetSystemTime` for direct/NTP steering
while the GPSDO path can instead trim the system clock rate. The upstream app set
local time using `offset + delay`; this build does not copy those bugs.

NTP is unauthenticated. Point it at a server you trust, normally on your LAN.
Only run elevated when you want automatic clock syncing. No background service,
registry keys, or install step are used. All client settings are remembered in
`%APPDATA%\NtpClient\gpsdo-calibration.ini`: ordered servers and per-server
intervals, sync checkboxes, all Sync settings dialog values (including rate mode,
time constant and slew limit), all `[NtpFilters]` values, and the learned pulse latency
per GPSDO serial. Delete
that file to forget all of them.

## Files

```text
src/ntp_core.h/.cpp   UDP/123 client, validation, metric math, clock setting
src/leo_experimental.h  NTP_LEO_EXPERIMENTAL compile-time switch (default off)
src/gpsdo.h/.cpp      experimental: native Leo Bodnar Mini HID monitor, UBX parser, TIM-TP UTC
src/nmea.h/.cpp       experimental: NMEA 0183 framer/parser and USB CDC monitor
src/clock_steer.h/.cpp  experimental: pure PI clock-rate steering controller
src/chart_window.h    shared GPS-detail chart time-window calculation
src/gui.cpp           native Win32 GUI, NTP chart, GPSDO panel + stats/charts window
src/cli.cpp           NTP (+ experimental GPSDO/NMEA) console front end
tests/core_tests.cpp  offline NTP arithmetic, delay-gate, wrap and error tests
tests/chart_window_tests.cpp  offline GPS chart time-window tests
tests/clock_steer_tests.cpp  offline PI convergence/clamp/deadband tests
tests/gpsdo_tests.cpp offline UBX-TIM-TP tests (captured real payload)
tests/nmea_tests.cpp  offline NMEA framing, checksum, talker, validity and state tests
res/                  icon, version resource, manifest
build.ps1             MinGW-w64 build + test script
dist/                 built executables and docs
```

## Build

Requirements: 64-bit Windows and MinGW-w64 `g++` plus `windres` (for example
MSYS2 UCRT64). The standard Windows import libraries `hid`, `setupapi`, `cfgmgr32`,
`ws2_32`, and the GUI libraries are supplied by MinGW. From PowerShell:

```powershell
pwsh -File .\build.ps1
```

The script compiles both GUI and both CLI variants plus all five test executables with
`-O2`, links the C++ runtime statically, runs the offline tests, and writes the
executables to `dist`: `NtpClient.exe` and `ntpclient-cli.exe` are the standard
NTP-only builds; `NtpClient-LeoExperimental.exe` and `ntpclient-cli-LeoExperimental.exe`
add `-DNTP_LEO_EXPERIMENTAL=1` and link the experimental GPSDO/NMEA/clock-steer code
(plus `hid`, `setupapi`, `cfgmgr32`). The standard exes do not link or contain any
Leo Bodnar code. Use `-DebugBuild` for an unstripped debug build. If `g++` is not on
PATH the script looks in the default MSYS2 UCRT64 and MINGW64 locations.

## Attribution and license

Thanks to **Jakub Parez**, the original author of the NTP-Client (CTU/VIN) LabWindows/CVI
gui this project replaces: the protocol behaviour and NTP UI metrics are based on his
work, and the icon is reused from his repository
([parezj/NTP-Client](https://github.com/parezj/NTP-Client)), distributed under the WTFPL.
The legacy CVI/Visual Studio implementation that once lived at the repository root has
been removed and is no longer maintained here; it remains available in his repository.
See `LICENSE.txt`.
The LBE-Mini stream-enable sequence and UBX command behaviour were informed by the
open-source [wittend/lbe-142x](https://github.com/wittend/lbe-142x) and
[fantuz/lbgpsdo](https://github.com/fantuz/lbgpsdo) projects; UBX message layouts follow
u-blox interface documentation. Our HID reader/parser is original native Win32 code.
See `LICENSE.txt`.
