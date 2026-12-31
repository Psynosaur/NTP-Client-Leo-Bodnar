# Troubleshooting

Start with the effective clock owner. Most confusing symptoms come from expecting the consensus to set the clock while the GPSDO owns it, or expecting a serverless GPSDO run while only one sync checkbox is ticked.

## Clock is not changing or is not what I expected

```mermaid
flowchart LR
  A["Clock is not changing as expected"] --> B{"Auto-sync clock checked?"}
  B -->|No| B1["No automatic clock owner; enable Auto-sync for NTP or GPSDO"]
  B -->|Yes| C{"GPSDO connected AND Use GPSDO time pulse checked?"}
  C -->|Yes| D{"GPSDO status good and pulse fresh?"}
  C -->|No| E{"Consensus verdict in NTP servers dialog"}
  D -->|No| D1["Fix GPS, connection, privilege, or steering failure; see GPSDO statuses below"]
  D -->|Yes| D2["GPSDO owns clock. Consensus is monitoring only. Check target, calibration, deadband, and rate chart."]
  E -->|"Consensus Ok"| E1["Check elevation, target offset, deadband, and sync minimum interval"]
  E -->|"No consensus"| E2["NTP intentionally writes nothing; resolve reference disagreement"]
  E -->|"InsufficientSources or standby"| E3["Primary-only fallback only for server 1; add fresh references or restore the primary"]
```

### Common causes

| Symptom | Likely reason | What to do |
| --- | --- | --- |
| Consensus verdict says Ok, but clock does not follow it | config.sync is false: either the GPSDO owns the clock with Auto-sync on, or Auto-sync is off. Evaluated verdict lines then say **(monitoring only)** | Expected if you did not intend NTP sync. To let NTP set the clock, tick Auto-sync and turn Use GPSDO time pulse off; otherwise inspect the GPSDO path. |
| Green OK status but clock still seems off | A correction below the deadband was intentionally skipped after the first sync; or NTP is monitoring-only | Check the target offset, deadband, actual consensus/standby offset, and ownership. |
| Run refuses to start with an empty NTP server | Both Auto-sync clock and Use GPSDO time pulse must be ticked, with the Mini connected, to allow a serverless GPSDO run | Connect the Mini, tick both boxes, and start again. |
| GPSDO checked but NTP still sets the clock | Auto-sync was off, or the Mini was not connected at START; the effective GPSDO-sync boolean requires all three conditions | Confirm connected state and both checkboxes before START; inspect the GPSDO status. |
| Clock jumps by many milliseconds and then rate steering looks idle | A direct SetSystemTime step occurred because the GPSDO error reached the step threshold, smooth mode was off, or precise APIs were unavailable | Check the step threshold and RateSteering, and whether the precise clock API exists on this Windows build. Steps are expected for acquisition. |
| Clock keeps walking with a rate adjustment after STOP | Restore may have failed because the privilege could not be enabled | Run elevated, check clock privilege, and STOP again. Recheck the Window Time service conflict below. |
| GPSDO-only run has no comparison lines | No NTP server configured, so NTP is off by design | Fill server 1 and restart to add comparison and calibration. |

## NTP status and verdict messages

| Message | Meaning in the code | Response |
| --- | --- | --- |
| No consensus | At least min_sources fresh usable references exist, but no overlap reaches majority floor(n/2)+1. NTP writes nothing. | Check that references are real, synchronized, and not falsetickers. Remember that majority voting is not authentication. |
| Consensus standby | Fewer fresh usable sources than min_sources. With enough configured references, the table says how many of how many are fresh. The primary-only median fallback may apply when server 1's reply is accepted. | Wait for slow references, repair failed/timeout references, or accept the primary-only path. Servers 2 through 5 default to 60 s intervals and need fresh samples. |
| no consensus (per row) | When the verdict is Ok, this fresh reference falls outside the winning majority overlap. When the verdict is NoConsensus, every fresh reference is marked because none is a truechimer. | Compare offsets and delays against the agreeing group; remove or repair a falseticker. With no majority, restore enough trustworthy, synchronized references first. |
| outlier ignored | Newest reply failed the display/history delay gate (or primary offset gate); last usable values remain visible. | Check for network stalls or a server timestamp step; a sustained genuine step is accepted after it dominates the window. |
| delayed reply ignored | Primary append_history classified the reply as delay-rejected. | Transient scheduler/network delay; no action usually needed. |
| clock-step outlier ignored | Primary offset gate rejected an isolated offset discontinuity while delay looked normal. | Wait for several consistent replies if it is a real step; investigate a one-off server timestamp glitch. |
| Consensus: waiting for usable reference samples | Run is active but no consensus evaluation has been published yet. | Check server reachability, timeout, and sync/delay gate warm-up. |
| Consensus: run stopped | Run is idle. | Start a run. |
| Admin rights needed | A clock call failed with ERROR_PRIVILEGE_NOT_HELD (for example, AdjustTokenPrivileges could not assign or enable SE_SYSTEMTIME_NAME). | Run as administrator and check the account/token clock-setting privilege. Elevation is required for SetSystemTime and the precise rate API. |
| Clock set failed | SetSystemTime failed with the displayed Windows error. | Check privilege, token policy, and the error code. |
| NTP error rows such as Timeout, Send failed, Bad response, KoD, Server unsynchronized | Query or validation failed; no sample is used. | Check address/port 123, firewall, server health, and reply validity. |
| Consensus verdict in server dialog says **(monitoring only)** | config.sync is false: Auto-sync is off, or Auto-sync is on with the GPSDO owning the clock. The consensus is informational only. | Expected if NTP is not meant to set the clock; otherwise enable the intended clock owner. |

## GPSDO status messages

| Message | Meaning | Response |
| --- | --- | --- |
| GPSDO missing | GPSDO-only run lost the device, or no Mini is connected. | Reconnect the USB device; the monitor retries discovery every 1.5 s. Make sure you are running the experimental executable. |
| Waiting for GPS | Connected, but fix_ok or UTC validity is false. | Check antenna, sky view, GNSS reception, and the fix type/satellite count. |
| Waiting... in GPSDO-only mode | No fresh valid pulse has yet produced a successful steering call. | Wait for fix and pulse; verify the TIM-TP fields are valid and fresh. |
| Waiting for NTP replies; clock sync from GPSDO time pulse | A mixed run started with GPSDO ownership; NTP is still waiting for its first comparison reply. | Normal briefly. NTP replies only feed charts/calibration here, not clock setting. |
| Status **Clock set failed** in a GPSDO-only run, with detail **Clock steering failed (Windows error N)** | A GPSDO precise API or step call failed. In NTP mode the same status appears with a SetSystemTime detail. | Check elevation, clock privileges, precise API availability, and the Windows error number. |
| clock: admin rights needed | GPSDO clock call was denied the SE_SYSTEMTIME_NAME privilege. | Run elevated. |
| clock: set failed (N) | Direct step or rate operation failed. | Check the Windows error and the token/clock policy. |
| Pulse cal shows **n/a (needs NTP)** and pulse latency says **uncalibrated** | No manual or learned pulse latency is currently valid. | Fill NTP server 1 and allow accepted primary replies while the GPSDO has fresh pulses, or enable manual latency by turning AutoCalibratePulseLatency off. The panel says NTP-calibrated whenever its validity flag is set, including a manually entered value. |
| Pulse cal never appears or never settles | Calibration needs an accepted server 1 NTP sample while the GPSDO is connected with a fresh pulse; defaults need 5 accepted observations and save the median. | Fill NTP server 1, enable AutoCalibratePulseLatency, wait for accepted replies, and check that the pulse is fresh. If server 1 is unreachable or rejected, use a manual value. |

## Configuration and environment problems

- **Settings seem ignored:** verify you are editing the loaded file under %APPDATA%\NtpClient, not a copied legacy INI. If NTPCLIENT_CONFIG_DIR is set, that directory wins.
- **Old settings did not migrate:** migration only copies the beside-the-EXE gpsdo-calibration.ini when the AppData target is absent. If AppData exists, it wins. If migration failed, the program avoids overwriting with defaults and can retry next start.
- **Two references compare but consensus stays standby:** default min_sources is 3. Lower ConsensusMinSources in [NtpFilters] only if you deliberately want two-source consensus; otherwise configure and refresh a third.
- **A new extra reference seems stale or drops out:** extra servers default to a 60 s poll interval, and a slot drops out of consensus when older than clamp(2 × its interval, 120 s, 600 s). An unreachable server never supplies a slot. Check its status, interval, and query timeout.
- **Pulse latency learned from the “wrong” source:** this build intentionally learns from NTP server 1, not the consensus. Reorder the servers or change server 1 if you need a different calibration anchor.
- **Changing filters resets charts:** confirming NTP filter changes clears in-memory history and leaves fresh state to build from new samples. This is intentional.

## Rate controller conflicts

Do not leave another clock-rate controller, such as the Windows Time service, running at the same time as GPSDO smooth rate steering. Two controllers can fight over the clock adjustment and invalidate the PI loop's assumptions. Choose one clock discipline strategy for the machine.

## Getting evidence

- Check the main status/detail lines and the consensus verdict in **Settings > NTP servers...**.
- For GPSDO questions, open **GPS stats & charts**: status, device serial/firmware, fix, pulse freshness, pulse offset, pulse cal, rate steering ppm, and tAcc/qErr.
- Use the NMEA stats window only for the serial stream; it is read-only and cannot explain a steering failure.
- For a CLI check, use ntpclient-cli.exe --server ... --count 1 without --sync to avoid changing the clock.

See [Configuration](Configuration.md), [NTP consensus](NTP-Consensus.md), [GPSDO time pulse](GPSDO-Time-Pulse.md), and [GPSDO system time + NTP consensus](GPSDO-System-Time-and-NTP-Consensus.md).
