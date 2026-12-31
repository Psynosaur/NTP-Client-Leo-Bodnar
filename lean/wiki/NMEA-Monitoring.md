# NMEA monitoring

Firmware v1.20 on the Leo Bodnar Mini adds a USB CDC serial interface alongside HID. The experimental client can open that serial stream and display read-only NMEA 0183 statistics. NMEA monitoring is independent of clock discipline and never replaces UBX TIM-TP or NTP.

> **Non-interference rule:** NMEA sentences never set the clock, never feed GPSDO pulse latency calibration, and never replace the UBX HID / TIM-TP steering path. The serial port has no 1PPS signal, and sentence arrival time includes USB and Windows delivery latency.

## Opening the monitor

- Click **NMEA stats...** at the bottom of the main window (experimental build; the button belongs to the GPSDO panel and appears while a Mini is connected). Opening the window scans the available COM ports and selects the last saved port if present, otherwise a port tagged **[Leo Bodnar Mini]**, otherwise the first available port. The status line says: “Choose a COM port and click Connect. NMEA monitoring is manual and never touches the clock.”
- Choose the port and click **Connect**. The GUI starts the reader on that explicitly selected port (the Mini's USB CDC interface is VID 1DD2, PID 2211, firmware v1.20+). If an explicit port fails to open or disappears mid-stream, the reader reports disconnected and ends, so the user must choose/Connect again.
- **Disconnect** or closing the window stops the reader and releases the COM port so another NMEA application can use it. The HID monitor remains independent and can keep feeding GPSDO data.
- Only firmware v1.20+ composite devices expose a Mini CDC port. Older firmware and the specialized v1.18 image do not; other COM ports may still be selected manually, but they are not the Mini path.
- The last connected port name is remembered in [NmeaSettings] PortName. The port dropdown labels the Mini interface when enumerated; the CLI's --nmea mode, unlike the GUI, uses automatic discovery restricted to the Mini's CDC interface.

## What the window reports

- Selected GNSS talker, COM port, last-sentence age, and live/reconnecting state
- RMC status and navigation mode, UTC date/time, and fix navigation status
- GGA fix quality, satellites used, HDOP, latitude/longitude, altitude MSL, and geoid separation
- Latest and median RMC receive timing (RMC timestamp minus PC time at receipt, up to 15 samples)
- Accepted sentence counts by type, checksum failures, malformed frames, ignored talkers, and semantically invalid data

The receive offset is an **arrival estimate for diagnostics**, not a clock correction. It has no tAcc, qErr, or pulse-epoch semantics like TIM-TP.

## Parser and validation rules

The NMEA code lives in src/nmea.h and src/nmea.cpp.

### Framing and talkers

- Framing is ASCII $...*hh<CR><LF>, limited to 82 bytes including delimiters. A new $ and the length limit prevent a corrupt sentence from swallowing the next one. Checksum failures and framing errors are counted separately.
- The address splits into talker and formatter. Accepted talkers are GP, GL, GA, GB, GI, GQ, and GN. Other talkers are counted and ignored.
- The parser does not assume $GP. RMC and GGA data are not merged across talkers: the selected talker owns fix and UTC validity, and a new talker replaces the active one only after three seconds without usable RMC/GGA data. GSA, GSV, and VTG are different: their DOP, satellite, and speed data from every accepted GNSS talker are merged into the pending epoch for charts and history, while they never select the talker or change RMC/GGA validity.

### RMC, GGA, and ZDA

- **RMC** is the UTC source. It requires a valid UTC time and date, status A, a valid mode when present (A, D, F, P, or R; older sentences without mode use status), a navigation status that is absent or S, C, or U (any other status letter is rejected), and valid degree/minute coordinates. Impossible dates, minute 60, and leap second 60 are rejected rather than rolled over. Two-digit years use a 1980..2079 pivot.
- **GGA** has UTC time-of-day but no date. It requires valid coordinates and fix quality 1..5; quality 0 and estimated/manual/simulator qualities 6..8 are marked invalid. A GGA row is shown as matched only when the same talker and UTC second match current RMC. GGA never invents a date.
- **ZDA** is parsed and counted when present, but it has no fix-validity field and is not the UTC source in this build. The observed Mini v1.20 stream sends RMC and GGA rather than ZDA.
- RMC and GGA validity expire independently after three seconds without that sentence type, even if VTG/GSA/GSV continue. Missing or invalid sentences, or three seconds without a complete sentence, clear validity flags.

## CLI diagnostics

```powershell
.\dist\ntpclient-cli-LeoExperimental.exe --nmea --count 5
```

--nmea is read-only and exits with error if no matching port appears within the discovery timeout. --sync is rejected with --nmea. See [CLI](CLI.md).

## Tests

tests/nmea_tests.cpp covers framing, checksums, talker selection, date/time validity, RMC/GGA matching, expiry, state transitions, and CLI-facing parsing helpers. The build script compiles and runs it offline.
