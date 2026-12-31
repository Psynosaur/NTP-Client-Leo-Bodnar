# CLI

There are two headless executables:

- **ntpclient-cli.exe** — NTP-only, one server per query loop. It can set the Windows clock with --sync.
- **ntpclient-cli-LeoExperimental.exe** — the same NTP mode plus read-only --gpsdo and --nmea diagnostic modes. It cannot set the clock from GPSDO data.

The headless CLI is deliberately smaller than the GUI. It has no multi-server consensus scheduler, GUI NTP history/gates, target offset, deadband, GPSDO pulse calibration, rate steering, or charts. It does not read the GUI INI settings for its run.

## NTP CLI

```text
ntpclient-cli.exe [options]
ntpclient-cli-LeoExperimental.exe [options]
```

| Option | Default | Meaning |
| --- | --- | --- |
| --server <host> | 192.168.1.127 | NTP server hostname or address |
| --count <n> | 1 | Number of queries (0 means until Ctrl+C), 0 to 1,000,000 |
| --interval <ms> | 2000 | Delay between NTP queries, 1 to 86,400,000 ms |
| --timeout <ms> | 3000 | NTP reply timeout, 1 to 60000 ms; in GPSDO/NMEA modes this is the discovery wait |
| --jitter-window <n> | 100 | Streaming NTP jitter window, 2 to 2000 samples |
| --sync | off | Set the UTC clock after each good NTP reply; requires administrator rights and an enabled clock-setting privilege |
| --help, -h | — | Print usage and exit 0 |

In NTP mode, each good reply prints the local time, offset, delay, jitter, delta, and stratum. Every raw reply is printed; the GUI display gates are not applied. With --sync, the CLI calls ntp_set_system_clock(result.sample.offset_ms) directly after each good reply. Because it has no target offset or consensus logic, it is a simple direct NTP step tool, not the GUI's multi-reference policy.

## Experimental diagnostic modes

| Option | Meaning |
| --- | --- |
| --gpsdo | Read Leo Bodnar Mini UBX time pulses instead of NTP. Prints the detected device then the next TIM-TP pulse line(s), including UTC, qErr, tAcc, fix, and satellites. |
| --nmea | Read the Mini firmware v1.20+ USB CDC NMEA stream and print one line per valid RMC sentence. |
| --gpsdo --nmea together | Rejected; choose one diagnostic mode |
| --sync with --gpsdo or --nmea | Rejected; --sync is NTP-only. GPSDO steering requires the GUI. |

--count in diagnostic modes limits the number of pulses or valid RMC samples (0 until Ctrl+C). --timeout is the wait for device discovery. --interval and --jitter-window are parsed general options but do not create a GPSDO steering loop.

## Exit codes

| Code | Meaning |
| --- | --- |
| 0 | Success, help, or requested sample count reached |
| 1 | NTP query error, NMEA/GPSDO discovery timeout, monitor start failure, or another runtime error |
| 2 | Bad arguments, unknown option, invalid numeric range, --sync with a diagnostic mode, or --gpsdo and --nmea together |
| 3 | Clock set failed in NTP --sync mode |
| 130 | Cancelled by Ctrl+C |

An NTP query error exits immediately with 1 in the CLI; it does not retry forever. A bad reply is an error, not a printed sample.

## Examples

```powershell
# Monitor one LAN server for five replies
.\dist\ntpclient-cli.exe --server 192.168.1.127 --count 5 --interval 1000

# Direct NTP clock setting; run elevated only when you intend to change UTC
.\dist\ntpclient-cli.exe --server 192.168.1.127 --sync --count 1

# GPSDO pulse diagnostics, no clock changes
.\dist\ntpclient-cli-LeoExperimental.exe --gpsdo --count 3

# NMEA v1.20 stream diagnostics, no clock changes
.\dist\ntpclient-cli-LeoExperimental.exe --nmea --count 10
```

## GUI command-line switches

The GUI executables accept a separate set of switches; these are not options of the headless CLI table above:

```text
NtpClient.exe --server <host> [--server <host> ...] --interval <ms>
              [--sync | --nosync] [--autostart] [--help]
```

- --server is repeatable up to five; the first is primary. CLI-added extras use a 60000 ms interval.
- --interval sets the primary interval, 50 to 86,400,000 ms.
- --sync or --nosync selects the startup automatic clock-setting state; --autostart begins querying immediately.
- GUI command-line server overrides replace remembered server/interval settings for that run and are not saved back.
- --help lists the full switch set for the build.

See [Configuration](Configuration.md) for saved values and [Troubleshooting](Troubleshooting.md) for failure messages.
