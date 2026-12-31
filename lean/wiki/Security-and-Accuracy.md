# Security and accuracy

This page states the trust boundaries and the practical accuracy limits of the lean client. The implementation is a native user-space Win32 client with optional HID/serial access; it is not a hardened time daemon.

## Trust boundaries

```mermaid
flowchart LR
  GNSS["GNSS RF: can be jammed or spoofed"] --> GPSDO["Leo Bodnar Mini GPSDO"]
  GPSDO -->|"USB HID, local machine"| APP["NTP Client process"]
  NTP["NTP servers: unauthenticated UDP"] -->|"UDP 123"| APP
  INI["Per-user INI: writable by the logged-in user"] <--> APP
  APP -->|"SE_SYSTEMTIME_NAME around clock calls"| CLK["Windows UTC clock"]
  GPSDO -->|"USB CDC, optional"| NMEA["NMEA monitor, read-only"]
  NMEA -.->|"never used for time"| APP
```

### NTP is unauthenticated

- NTP queries and replies have no cryptographic authentication. An on-path attacker can alter timestamps, replay or inject replies, or redirect DNS. The client validates message shape and consistency, not origin authenticity.
- Multi-reference consensus is **fault tolerance against some falsetickers**, not security against a coordinated majority of bad or spoofed sources. If an attacker controls or spoofs enough of the configured references, they can win the weighted majority.
- Use trusted LAN/ISP sources. Do not expose the machine to a hostile network while expecting consensus to protect UTC. NTP over UDP 123 has no transport encryption.
- The headless CLI --sync trusts a single server even more directly; it has no consensus.

### GPSDO and GNSS

- The Leo Bodnar Mini is a local USB device discovered by VID/PID and opened through Windows HID. Local USB or device-firmware compromise is outside the application's defense.
- GNSS signals can be jammed or spoofed. TIM-TP qErr, tAcc, RAIM, and satellite counts describe receiver estimates; they are not independent proof that the pulse epoch is truthful or that the PC received it promptly.
- The 18 s GPS−UTC offset is a compiled constant (in force since 2017-01-01). If UTC leap seconds change, the program does not automatically learn the new offset; it would need a code update.
- Only a UTC-valid TIM-TP is used. NAV-PVT UTC is used for receiver status/telemetry, not as the pulse-steering epoch.

### Local privilege and persistence

- Clock writes require elevation. ntp_set_system_clock and the precise rate path enable SE_SYSTEMTIME_NAME for the operation and restore the previous token state. Do not leave an elevated process running unnecessarily or disable machine-wide clock policy.
- The application does not install a service, does not listen as an NTP server, and does not require registry changes. It makes outbound NTP client queries only when a run includes NTP.
- Settings, including server addresses and per-device calibration, are plain INI data under the user's AppData. Any process running as that user can edit them. Protect the profile/ACL if local configuration integrity matters.
- The historical configuration migration copies a beside-the-EXE INI once when no AppData file exists. A user with write access to the executable directory can influence that first migration.

### Rate-controller interference

Do not run another clock-rate controller, such as Windows Time service, alongside GPSDO smooth rate steering. The program captures the pre-existing adjustment, applies its PI trim, and restores the captured value on STOP/disconnect/close/settings changes. A competing controller can change the clock state underneath it.

## Accuracy budget

### NTP path

- NTP offset error depends on server clock quality and network path asymmetry. The client accounts for server processing time using T2/T3 and monotonic client RTT, but cannot remove asymmetric routing or queuing.
- The GUI delay gate rejects high-RTT outliers; the offset gate rejects isolated timestamp discontinuities; consensus weighting favors lower lambda (lower delay and jitter, shallower stratum). These are robust heuristics, not a formal bound.
- NTP corrections are **steps** via SetSystemTime. There is no smooth NTP slew loop and no NTP rate steering in this code. The target offset and deadband gate when a step is attempted; time between steps depends on polling and SyncMinIntervalMs.

### GPSDO path

- TIM-TP arrives over USB. The epoch has receiver precision (qErr and tAcc describe the receiver's internal pulse estimates), but the PC-side offset uses the host timestamp when the USB HID report is read. USB transport, HID polling, Windows scheduling, and the selected filter window all affect the measurement.
- The monitor polls on a 200 ms cadence; actual report arrival and pulse cadence are device/driver dependent. Steering runs once per full N median window, not on every report.
- Pulse-latency calibration subtracts the filtered raw pulse offset from an accepted NTP server 1 sample offset. That anchors the result to the primary NTP reference's path and local clock, not the consensus. Calibration candidates are accepted only in 0 to 50 ms.
- Smooth rate steering applies a PI loop to the Windows precise clock adjustment. It removes repeated millisecond phase steps, but it is still a slow control loop with a time constant, deadband, slew clamp, and step escape hatch. The practical LAN target of about ±1 ms in the README is not a hard real-time guarantee.
- If precise APIs are unavailable, the path falls back to direct steps. SetSystemTime has millisecond-scale resolution and steps introduce discontinuities.
- NMEA serial timing, GGA/RMC receipt age, and sentence offsets are diagnostic only and never participate in steering.

### What would be needed for stronger traceability

- A hardware 1PPS signal captured by a timestamping input (for example a NIC/GPIO PTP hardware clock) rather than userspace USB HID reports
- A PTP/hardware-timestamp path with known delay calibration
- Authenticated or trusted time sources and an independent security boundary
- A disciplined local oscillator loop with validated leap-second data if the GPS−UTC offset changes

## Safe operating recommendations

1. Run the GUI elevated only while you want automatic clock setting; otherwise leave Auto-sync off and monitor.
2. Prefer at least three independent, trustworthy NTP references for consensus. Understand that a bad majority still wins.
3. Use GPSDO sync when the local pulse path is better than the network path, but keep NTP server 1 configured long enough to learn pulse latency if automatic calibration is enabled.
4. Do not run competing clock-rate controllers.
5. Treat qErr, tAcc, consensus OK, and “no consensus” as diagnostics, not security attestations.
6. Delete the per-user INI if you need to discard learned calibration and server settings.
