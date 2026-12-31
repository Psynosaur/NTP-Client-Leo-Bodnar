# NTP client and filters

The NTP client core (src/ntp_core.h and src/ntp_core.cpp) implements a small NTPv4-style unicast request/response exchange over UDP port 123. It performs packet validation, timestamp arithmetic, delay screening, offset screening, and clock writing. The GUI adds multi-reference polling and consensus; the headless CLI uses one NtpClient instance directly.

## Exchange and validation

```mermaid
sequenceDiagram
    autonumber
    participant Caller as Worker or CLI
    participant NTP as NtpClient
    participant DNS as Resolver
    participant Server as NTP server
    Caller->>NTP: query(server, timeout_ms, cancel_generation)
    NTP->>DNS: Resolve hostname or address
    DNS-->>NTP: Candidate addresses
    NTP->>Server: UDP 123, 48-byte request
    Note over NTP,Server: Request header 0x23: LI 0, version 4, client mode, T1 in transmit timestamp
    Server-->>NTP: Reply with receive T2 and transmit T3
    NTP->>NTP: Record T4 and monotonic elapsed time around recv
    NTP->>NTP: Validate size, version, mode, originate, stratum, leap, timestamps
    NTP->>NTP: Compute offset, delay, and streaming jitter
    NTP-->>Caller: NtpQueryResult with sample or error status
```

The request sets NTP header bytes including 0x23 (leap 0, version 4, client mode 3), poll 4, precision −23, and the client transmit timestamp T1 at byte offset 40. The client uses GetSystemTimePreciseAsFileTime when available, falling back to GetSystemTimeAsFileTime. The round-trip timing uses QueryPerformanceCounter so local clock adjustments do not distort delay.

Validation includes:

- reply at least 48 bytes;
- reply version 3 or 4, mode 4 (server);
- reply originate timestamp equals the request transmit timestamp;
- stratum 0 is a Kiss-o'-Death with the four-character code extracted from the reference ID;
- stratum 16 or higher, or leap indicator 3, means the server is unsynchronized;
- T2 and T3 are both nonzero;
- arithmetic produces finite measurements, nonnegative server processing time, delay no less than −0.25 ms (negative quantization is clamped to zero), and plausible timestamp relationships.

## Metrics

Timestamps T1 through T4 are the client transmit, server receive, server transmit, and client receive times. The client computes:

```text
d1 = T2 - T1
d2 = T3 - T4
offset_ms = ((d1 + d2) / 2) * 1000 / 2^32
server_processing_ms = (T3 - T2) * 1000 / 2^32
elapsed_ms = monotonic client round-trip time around send and receive
delay_ms = max(0, elapsed_ms - server_processing_ms)
```

- **offset** is the true NTP clock offset: add it to the local clock. A positive offset means the local clock is behind.
- **delay** is network round-trip time with server processing removed. It is not the raw client RTT.
- **jitter** in the GUI is the mean absolute change between consecutive accepted delay samples over the configured jitter window (default 100; zero until two exist). The raw NtpSample.jitter_ms from a client is its streaming mean absolute delay difference over its configured window; consensus uses that per-source value.
- **delta** is a legacy display/chart value: offset + delay. Clock correction never adds delay.
- Each successful query also estimates the server UTC at receipt in NtpSample.server_time_filetime for chart placement.

## Primary history gates

The main GUI applies gates before a primary sample is plotted or used for readings, jitter, or pulse calibration. The primary raw samples are appended to the configured history (default 200 points) and then classified.

### Display delay gate

```text
limit = early_limit_ms                                      during warm-up
limit = max(minimum_limit_ms, median_multiplier * median)    afterwards
```

Defaults: window 15, warm-up 4, early limit 10 ms, minimum limit 5 ms, multiplier 4. The current candidate is included in the delay window. A reply over the limit is not plotted or used for metrics; the detail line can say delayed reply ignored.

### Offset gate

For delay-clean samples, the primary offset is compared with recent delay-clean offsets:

- during warm-up (default one sample), compare the new offset with the previous offset within the early limit (default 100 ms);
- afterwards, limit = max(minimum limit, MAD multiplier × median absolute deviation), with defaults window 5, minimum 100 ms, multiplier 8.

A single one-second timestamp glitch is rejected; a sustained step is accepted once it dominates the window. A rejected point can say clock-step outlier ignored. Delta avg uses accepted samples only, trimming the configured number from each end once the minimum accepted count is reached (defaults: trim 1 each side from 5 samples).

### Comparison-reference gate

Servers 2 through 5 each keep their own delay history. During warm-up they use the more permissive reference rule max(early limit, multiplier × lower median so far) on the display gate; afterwards they use the same median-adaptive rule as the primary. An outlier reply leaves the last usable Offset and Delay in the table, marks outlier ignored, increments the poll count, and does not update the latest usable comparison point. Their latest usable offsets feed the consensus slots independently in the worker.

## Clock-sync delay gate

The worker uses a separate, stricter gate for the clock-affecting primary path and for update of the primary consensus slot. Defaults: window 15, warm-up 4, early limit 10 ms, minimum limit 4 ms, multiplier 3. See [NTP consensus](NTP-Consensus.md). The GUI display and main chart use the display gate; these gates can therefore classify a single reply differently.

## SetSystemTime and privilege

```text
current UTC from now_utc_filetime()
target ticks = current FILETIME ticks + offset_ms * 10,000
FileTimeToSystemTime(target)
enable SE_SYSTEMTIME_NAME for the call
SetSystemTime(UTC)
restore token privilege state
```

The helper rejects non-finite offsets and out-of-range FILETIME values. Windows requires elevation for SE_SYSTEMTIME_NAME; simply being elevated is not enough, so the helper opens the process token, enables the privilege for the operation, and restores the previous state through NtpSystemTimePrivilege. Error ERROR_PRIVILEGE_NOT_HELD maps to the GUI's Admin rights needed status. Other failures are reported as clock-set errors.

This helper is used for NTP corrections, the primary-only standby, and GPSDO direct steps (including smooth-mode steps at the step threshold). It is not used for smooth GPSDO rate trims or their restore path: those call SetSystemTimeAdjustmentPrecise directly inside their own NtpSystemTimePrivilege guard.

## NTP configuration surfaces

- Up to five ordered servers in the GUI. Server 1 is primary for charts, pulse calibration, and standby; all fresh servers participate in consensus.
- Per-server intervals (50 ms to 86,400,000 ms). The primary defaults to 2000 ms; additional servers default to 60000 ms.
- Query timeout (default 3000 ms, 200 to 60000 ms).
- History, jitter window, delay gates, offset gate, clock-sync delay gate, sync minimum interval, and consensus minimum/stratum allowance are all in [NtpFilters]. See [Configuration](Configuration.md).
- Sync target offset, NTP deadband, and NTP standby median count are in [SyncSettings].

## Headless CLI difference

The CLI does not instantiate the multi-reference scheduler or the GUI history gates. It creates one NTP client, queries one server per iteration, prints every good raw reply, and with --sync calls ntp_set_system_clock(result.sample.offset_ms) immediately after each good reply. It has no target offset, consensus, deadband, or GPSDO steering. See [CLI](CLI.md).

## Tests and compatibility

tests/core_tests.cpp exercises timestamp arithmetic, wrapping, metric validation, delay and offset gates, reference warm-up behavior, server-list rules, and related filter setting validation. The core follows the metric naming and protocol behavior of the original NTP-Client by Jakub Parez while fixing timestamp and clock-handling defects described in the project README. NTP is unauthenticated; see [Security and accuracy](Security-and-Accuracy.md).
