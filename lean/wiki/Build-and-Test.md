# Build and test

The project builds four executables and six offline test programs with MinGW-w64 g++ and windres. It has no Visual Studio project, .NET runtime, or installer requirement.

## Prerequisites

- 64-bit Windows
- MinGW-w64 g++ and windres, for example MSYS2 UCRT64
- PowerShell

If g++ is not on PATH, build.ps1 checks the default MSYS2 UCRT64 and MINGW64 locations.

## Build

From the repository root:

```powershell
pwsh -File .\build.ps1
```

For an unstripped debug build:

```powershell
pwsh -File .\build.ps1 -DebugBuild
```

The script:

1. Compiles resources with windres for the standard and experimental variants.
2. Compiles the two GUI and two CLI executables.
3. Statically links the C++ runtime and relevant Windows import libraries.
4. Builds and runs all offline tests, stopping on the first failure.
5. Copies README.md and LICENSE.txt into dist.

Common compiler flags are -std=c++17, -Wall, -Wextra, -Wshadow, -DUNICODE, -D_UNICODE, -fno-exceptions, -fno-rtti, -ffunction-sections, and -fdata-sections. Release uses -O2 -DNDEBUG and stripped static linking; -DebugBuild uses -O0 -g.

## Outputs

| File in dist | Build | What it includes |
| --- | --- | --- |
| NtpClient.exe | standard GUI | NTP consensus, primary standby, filters, charts. No GPSDO/NMEA/clock-steer code. |
| NtpClient-LeoExperimental.exe | experimental GUI | Adds GPSDO HID monitor, TIM-TP steering, NMEA monitor, rate controller, device settings, GPS details charts |
| ntpclient-cli.exe | standard CLI | Single-server NTP monitor and optional --sync |
| ntpclient-cli-LeoExperimental.exe | experimental CLI | Adds read-only --gpsdo and --nmea |

The experimental builds define NTP_LEO_EXPERIMENTAL=1 and link hid, setupapi, and cfgmgr32 in addition to the common Windows libraries. The standard executables do not link or contain Leo Bodnar code.

## Offline tests

build.ps1 builds and runs these programs into the build directory:

| Test executable | Source | Coverage |
| --- | --- | --- |
| core_tests.exe | tests/core_tests.cpp + src/ntp_core.cpp | NTP timestamp/metric arithmetic, validation, delay and offset gates, reference warm-up, server list rules, settings validation |
| ntp_consensus_tests.exe | tests/ntp_consensus_tests.cpp + src/ntp_consensus.cpp | Agreement, falsetickers, no-majority camps, majority-of-five, lambda weighting/clamping, min-source rules, edge cases |
| clock_steer_tests.exe | tests/clock_steer_tests.cpp + src/clock_steer.cpp | PI convergence, deadband, step threshold, clamps, long-gap integrator hold, reciprocal ticks conversion |
| chart_window_tests.exe | tests/chart_window_tests.cpp | GPS chart time-window and axis-range helpers |
| gpsdo_tests.exe | tests/gpsdo_tests.cpp + src/gpsdo.cpp + src/ntp_core.cpp | Captured TIM-TP decode, UTC/GNSS base conversion, qErr validity, median filter, device config and PLL solver |
| nmea_tests.exe | tests/nmea_tests.cpp + src/nmea.cpp + src/ntp_core.cpp | NMEA framing, checksums, talkers, RMC/GGA validity and expiry, state |

## Manual verification

```powershell
# Show GUI switch help without starting a run
.\dist\NtpClient-LeoExperimental.exe --help

# Read-only CLI smoke checks
.\dist\ntpclient-cli.exe --server 192.168.1.127 --count 3
.\dist\ntpclient-cli-LeoExperimental.exe --gpsdo --count 1
.\dist\ntpclient-cli-LeoExperimental.exe --nmea --count 1
```

- Do not use --sync or GPSDO clock sync unless you intend to change the machine's UTC clock and have the privileges to do so.
- For isolated GUI or test runs, set NTPCLIENT_CONFIG_DIR to a disposable directory before launching; this bypasses the real AppData settings and legacy migration.
- A real GPSDO sync verification needs the experimental GUI, a connected Mini with a valid fix, Auto-sync clock and Use GPSDO time pulse ticked, and elevation. Fill NTP server 1 if you want concurrent comparison and pulse-latency learning.
- On unit tests, offline means no Windows clock is written and no live NTP or device access is required except where a test explicitly checks pure parsing. The build script runs them automatically; individual test executables can be rerun from build.

See [Architecture](Architecture.md), [Configuration](Configuration.md), and [Troubleshooting](Troubleshooting.md).
