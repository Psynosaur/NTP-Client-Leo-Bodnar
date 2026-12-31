# Architecture

The application is a native Win32 C++17 program. It has one GUI thread, one NTP worker thread, one always-running GPSDO monitor thread in the experimental build, and an on-demand NMEA reader thread between Connect and Disconnect in the NMEA window. Background threads hand results to the GUI with posted window messages; the GUI owns charts, controls, history, and user-visible status.

## Component view

```mermaid
flowchart LR
  subgraph GUI["Main GUI thread"]
    UI["Controls, status, metrics"]
    HIST["NTP history and chart"]
    CAL["Pulse calibration"]
    GPSUI["GPSDO details and charts"]
  end
  subgraph WORKER["NTP worker thread"]
    SCHED["Per-server due scheduler"]
    CLIENT["NtpClient instances, UDP 123"]
    GATE["Delay gates and fresh slots"]
    CONS["Consensus math"]
    NTPCLK["NTP clock writer"]
  end
  subgraph GD["GPSDO monitor thread, experimental"]
    HID["HID discovery and UBX reader"]
    TIMTP["TIM-TP decode and raw pulse offsets"]
    RATE["Rate steering or direct step"]
  end
  NMEA["NMEA monitor thread, on demand"]
  DEV["Leo Bodnar Mini"]
  SRV["NTP servers"]
  WIN["Windows UTC clock and privileges"]
  UI -->|"START / STOP, snapshots, INI"| SCHED
  SCHED --> CLIENT
  CLIENT <-->|"UDP NTPv4"| SRV
  CLIENT --> GATE
  GATE --> CONS
  CONS --> NTPCLK
  NTPCLK -->|"SetSystemTime"| WIN
  CLIENT -->|"ResultMessage"| UI
  CONS -->|"Consensus snapshot"| UI
  UI --> HIST
  UI --> CAL
  CAL -.->|"latency atomics"| RATE
  HID <-->|"HID feature and input reports"| DEV
  HID --> TIMTP
  TIMTP -->|"GpsDoUiMessage"| UI
  TIMTP --> RATE
  RATE -->|"SetSystemTime or SetSystemTimeAdjustmentPrecise"| WIN
  UI --> GPSUI
  NMEA <-->|"USB CDC"| DEV
  NMEA -->|"NmeaUiMessage"| GPSUI
```

## Build variants

| Target | Source composition | Clock capability |
| --- | --- | --- |
| NtpClient.exe | gui.cpp, ntp_core.cpp, ntp_consensus.cpp | NTP consensus with primary-only standby. No GPSDO or NMEA symbols are compiled in. |
| NtpClient-LeoExperimental.exe | adds gpsdo.cpp, nmea.cpp, clock_steer.cpp and GPSDO/NMEA UI | NTP path, GPSDO pulse path, NMEA stats, GPSDO device settings, details charts |
| ntpclient-cli.exe | cli.cpp, ntp_core.cpp, ntp_consensus.cpp | One NTP server at a time; --sync applies each good sample directly |
| ntpclient-cli-LeoExperimental.exe | adds gpsdo.cpp, nmea.cpp | Same NTP --sync path, plus read-only --gpsdo and --nmea diagnostics |

NTP_LEO_EXPERIMENTAL is the compile-time switch. The build script defines NTP_LEO_EXPERIMENTAL=1 only for the Leo experimental targets and links hid, setupapi, and cfgmgr32 for them.

## Threads and timers

| Context | Lifetime | Responsibility |
| --- | --- | --- |
| Main GUI thread | Process lifetime | Window, controls, dialogs, 50 ms local clock timer, painting, settings, chart histories, calibration update, final status display |
| NTP worker | Process lifetime; active only while a run has NTP enabled | Polls each configured reference when due, runs consensus after every poll, applies NTP clock writes only when config.sync is true |
| GPSDO monitor | Experimental build; process lifetime | Finds the Mini, enables the volatile UBX stream, polls TIM-TP on a 200 ms cadence, processes reports, calls the GPSDO callback |
| NMEA monitor | Experimental build; from **Connect** until **Disconnect** or the NMEA window closes | Reads the explicitly selected COM port and reports validated NMEA state; never writes the clock |
| GPS details/GPS stats timers | While their windows are open | Refresh charts around the latest state; for example the GPS details window uses a 250 ms timer |

The NTP worker is a single serial polling loop. Each reference has its own due time (next_due[i]); the worker picks the first due reference, performs the query, then sets that reference's next due time from the completion time. A slow query therefore delays other due references temporarily, but it does not change their configured intervals. A new run sets every configured reference due immediately.

## Data and synchronization model

- The GUI snapshots run configuration under g_state_cs when START or STOP changes it. The worker copies the shared configuration at the top of each loop iteration.
- NTP results travel in heap-allocated ResultMessage objects posted to the window. The GUI discards messages whose run generation is stale.
- Consensus snapshots are stored under g_consensus_lock and read by the main window and server dialog.
- GPSDO states travel in GpsDoUiMessage objects posted to the window. The monitor callback also owns the steering-side pulse ring buffer and calls the controller directly.
- Clock-rate hardware state (original adjustment, applied ticks, controller state) is guarded by g_clock_rate_lock; selected steering settings are atomics.
- Run cancellation increments g_generation. Queries check the generation during their 50 ms select slices, and posted results from an old run are ignored.

## Run lifecycle

```mermaid
flowchart LR
  IDLE["Idle: Disabled"] -->|"START validated"| BOOT["Create run generation and clear histories"]
  BOOT --> MODE{"Effective clock owner"}
  MODE -->|"GPSDO path"| GP["Set gpsdo_clock_sync, restore old rate loop, NTP config.sync = false"]
  MODE -->|"NTP path"| NP["NTP config.sync = true, GPSDO clock sync false"]
  GP --> RUN["Running"]
  NP --> RUN
  RUN -->|"STOP"| STOP["Invalidate generation, disable clock sync, restore GPSDO rate adjustment"]
  STOP --> IDLE
  RUN -->|"Close, GPSDO disconnect, or relevant settings change"| RESTORE["Restore captured GPSDO adjustment and reset controller"]
  RESTORE --> RUN
```

Direct NTP corrections and GPSDO direct steps are time steps. Restoring the GPSDO rate adjustment only restores clock-rate control; it does not undo elapsed time steps.

## Source of truth and scope

The wiki describes the tree under this repository's src and tests directories. The NTP consensus implementation is in src/ntp_consensus.cpp. The Windows integration, threads, history, and UI live largely in src/gui.cpp. The GPSDO monitor and UBX decoding live in src/gpsdo.cpp. The NMEA reader lives in src/nmea.cpp. Pure clock-steering math lives in src/clock_steer.cpp.

The consensus code is intentionally a simplified, testable RFC 5905-style implementation: it does not track NTP root delay or root dispersion, and it does not authenticate servers. See [NTP consensus](NTP-Consensus.md) and [Security and accuracy](Security-and-Accuracy.md).
