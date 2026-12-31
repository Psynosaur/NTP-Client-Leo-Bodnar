# NTP Client (lean) Wiki

A native Windows NTPv4 client with an optional, experimental Leo Bodnar Mini GPSDO path. The application can monitor several NTP references, compute an RFC 5905-style majority consensus, and discipline the Windows UTC clock from a GPSDO pulse. This wiki explains what the code actually does, with particular attention to the two clock-setting paths.

> **Clock-ownership rule:** the NTP consensus and the GPSDO pulse path are **separate clock owners**. When **Auto-sync clock** is on, **Use GPSDO time pulse** is checked, and a Mini is connected at START, the GPSDO owns the clock. NTP servers may still be polled, and the consensus still appears in the UI, but the NTP worker skips every clock write. The GPSDO path learns pulse latency from **NTP server 1 only**, not from the consensus.

## The 60-second model

```mermaid
flowchart LR
  subgraph REFS["NTP references, up to 5"]
    S1["Server 1"]
    SX["Servers 2 through 5"]
  end
  NW["NTP worker"]
  CON["Consensus and verdict"]
  CAL["Pulse-latency calibration"]
  subgraph GPS["Experimental GPSDO path"]
    MON["GPSDO HID monitor"] --> PULSE["TIM-TP pulse offset"]
    PULSE --> STEER["PI rate steering or direct step"]
  end
  CLK["Windows UTC clock"]
  S1 --> NW
  SX --> NW
  NW --> CON
  S1 -.->|accepted primary sample| CAL
  CAL -.->|latency per serial| STEER
  CON -.->|sets clock only when GPSDO sync is off| CLK
  STEER -->|when GPSDO sync is on| CLK
```

### The five rules that explain almost everything

1. **NTP-only sync:** with **Use GPSDO time pulse** off, the NTP worker may set the clock. With at least **3 fresh usable references** (configurable in the INI), the majority consensus supplies one weighted correction. With fewer, the primary reference leads alone (**consensus standby**). With a majority disagreement (**No consensus**), nothing is written.
2. **GPSDO sync:** with both **Auto-sync clock** and **Use GPSDO time pulse** active, the NTP worker sets config.sync to false. The GPSDO path filters TIM-TP pulse offsets, adds a per-serial learned (or manual) latency, subtracts the target offset, and applies either smooth rate steering or a direct step.
3. **The consensus never calibrates or steers the GPSDO.** The experimental GUI still computes and displays it, usually with the suffix **(monitoring only)**.
4. **NTP server 1 still matters in GPSDO mode.** If it is filled and its reply passes the primary history gates, it can auto-learn the USB pulse latency. If it is blank, the GPSDO uses the saved, manual, or zero latency.
5. **The GUI has these paths. The CLI does not.** The CLI can set the clock from one NTP server with --sync; its --gpsdo and --nmea modes are diagnostics only.

## Choose the right page

| Question | Page |
| --- | --- |
| Exactly how do GPSDO, NTP servers, consensus, and the Windows clock interact? | [GPSDO system time + NTP consensus](GPSDO-System-Time-and-NTP-Consensus.md) |
| What does the Marzullo-style consensus calculate, and when can it sync? | [NTP consensus](NTP-Consensus.md) |
| How are TIM-TP pulses decoded, filtered, calibrated, and turned into clock rate or a step? | [GPSDO time pulse](GPSDO-Time-Pulse.md) |
| How does the NTPv4 query, filtering, and chart math work? | [NTP client and filters](NTP-Client.md) |
| How are the threads, timers, builds, and files organized? | [Architecture](Architecture.md) |
| Where are every setting, INI key, default, and range? | [Configuration](Configuration.md) |
| How do I run the headless tools? | [CLI](CLI.md) |
| How does the read-only NMEA monitor fit in? | [NMEA monitoring](NMEA-Monitoring.md) |
| How do I build and test? | [Build and test](Build-and-Test.md) |
| Why is the clock not changing, or why does the UI say this? | [Troubleshooting](Troubleshooting.md) |
| What are the trust boundaries and accuracy limits? | [Security and accuracy](Security-and-Accuracy.md) |
| Which source file implements which behaviour? | [Source map](Source-Map.md) |

## Build variants

| Executable | Clock setting | GPSDO / NMEA |
| --- | --- | --- |
| NtpClient.exe | Multi-reference NTP consensus + primary standby | Absent; no Leo Bodnar code linked |
| NtpClient-LeoExperimental.exe | NTP path above, or GPSDO pulse path | HID GPSDO, NMEA stats, device settings, charts |
| ntpclient-cli.exe | Single-server NTP with --sync | Absent |
| ntpclient-cli-LeoExperimental.exe | Single-server NTP with --sync | Read-only --gpsdo and --nmea diagnostics |

## Operational facts

- Target OS: 64-bit Windows. The clock interface is Windows UTC (SetSystemTime or SetSystemTimeAdjustmentPrecise).
- Elevation is required for clock writes; the process enables SE_SYSTEMTIME_NAME only around each clock operation.
- The standard NTP path uses UDP port 123. NTP is unauthenticated.
- There is no installer, background service, or registry setup in this source tree.
- Settings and per-device calibration live in %APPDATA%\NtpClient\gpsdo-calibration.ini. NTPCLIENT_CONFIG_DIR overrides the directory.
- NTP and GPSDO runtime histories and charts are in memory and reset on START. NMEA telemetry history persists until its Clear button or process exit. Settings and pulse calibration persist.

## Misconceptions to avoid

- **Myth:** consensus plus GPSDO combines into one correction. **Actual:** only one path writes the clock; consensus is monitoring-only while GPSDO sync is enabled.
- **Myth:** GPSDO mode needs three NTP servers. **Actual:** the NTP server can be blank for a GPSDO-only run. Three servers affect consensus, not GPSDO steering.
- **Myth:** ticking Use GPSDO time pulse is enough. **Actual:** Auto-sync clock must also be ticked, the Mini must be connected, and the run must be elevated.
- **Myth:** NTP server 1 is unused in GPSDO mode. **Actual:** it feeds the comparison chart and can auto-learn pulse latency. Consensus and servers 2 through 5 do not feed calibration.
- **Myth:** a ±1 ms target is a hard real-time guarantee. **Actual:** USB delivery latency and Windows scheduling still limit the pulse path. See [Security and accuracy](Security-and-Accuracy.md).
