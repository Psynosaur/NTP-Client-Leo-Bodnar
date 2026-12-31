# NTP multi-reference consensus

The lean GUI can query up to five ordered NTP references. With enough fresh references it applies an RFC 5905-style majority intersection and combines the surviving truechimers into one correction. With too few fresh references it uses a primary-only standby. With a majority disagreement it writes nothing.

The pure math is in src/ntp_consensus.h and src/ntp_consensus.cpp; orchestration is in worker_main in src/gui.cpp. The algorithm is intentionally lighter than a full NTP implementation: it does not track root delay or root dispersion, and NTP itself is unauthenticated.

## Where a reference goes

```mermaid
flowchart LR
  POLL["Reference becomes due in the NTP worker"] --> QUERY["NtpClient.query: UDP 123 round trip"]
  QUERY --> OK{"Query Ok?"}
  OK -->|No| KEEP["No slot replacement; consensus still replanned from fresh old slots"]
  OK -->|Yes| SAMPLE["Offset, delay, jitter, stratum, server time"]
  SAMPLE --> GATE["Gate delay window: primary uses sync gate, extras use display gate"]
  GATE --> PASS{"Gate passes?"}
  PASS -->|No| OLD["Previous slot stays valid until freshness expires"]
  PASS -->|Yes| SLOT["Slot records sample and arrival tick"]
  KEEP --> FRESH["Collect slots within freshness limit"]
  OLD --> FRESH
  SLOT --> FRESH
  FRESH --> CONS["ntp_compute_consensus"]
  CONS --> VERDICT["Publish consensus snapshot and verdict"]
  VERDICT --> APPLY{"NTP owns clock AND query Ok AND interval elapsed?"}
  APPLY -->|No| NOWRITE["No NTP clock write"]
  APPLY -->|Yes| WRITE["Apply consensus correction or eligible primary fallback"]
```

### Ordering and cadence in the worker

- Every reference has its own configured interval (50 ms to 24 hours). Its next due time is stored separately. A slow reference does not make the others poll at its rate.
- A new run makes all configured references due immediately.
- Queries are performed sequentially by the one worker thread. A slow query can delay another already-due poll temporarily; due times are not shortened or shared.
- The worker republishes the consensus snapshot even when the newest query returns an NTP error, because prior slots may still be fresh. Cancelled or stale-generation queries skip that iteration. A clock write, however, requires that the current query result itself is Ok.
- The primary reference is the first configured server. Servers 2 through 5 are comparison references in the table, but every fresh one is a consensus voter; they are not merely passive monitors.
- The main NTP chart, the primary history gates, pulse calibration, and the primary-only standby path use server 1. The consensus is the only path that combines servers 2 through 5 into a clock correction.

## Step 1: which samples are fresh

A reference contributes a slot only after:

1. its NTP query returned Ok; and
2. its delay passed the appropriate gate.

The slot age limit is:

```text
freshness_limit_ms(i) = clamp(2 * interval_ms[i], 120000, 600000)
```

That is at least two of the reference's own poll cycles, and never less than two minutes or more than ten minutes. A reference therefore does not flicker out between its own normal replies, but a very old sample cannot remain a voter indefinitely.

The primary slot uses the clock-sync delay gate; extra references use the display delay gate. Primary gating runs ntp_delay_passes_filter. Extra references run ntp_reference_delay_passes_filter, which has a more permissive warm-up so an Internet path with 20 to 200 ms baseline delay can join the vote. After warm-up, both use the configured median-adaptive rule.

A gate-failed reply does not erase the worker's previous usable slot. If that slot is still within the freshness limit, it can keep voting. The server table is a separate view: server 1's table/history uses the display-delay and offset gates, while its worker consensus slot uses the stricter sync-delay gate. A reply can therefore update the table while the consensus keeps the older slot until freshness expires. Extra references use display-gate logic for both the table and the worker slot. The outlier-ignored label comes from the display/history path; the consensus vote is based on the worker's fresh slots.

## Step 2: correctness intervals

For each fresh usable source i, the error radius is:

```text
raw_lambda_i = 0.5 * delay_i + jitter_i + stratum_allowance_ms * max(stratum_i - 1, 0)
lambda_i = clamp(raw_lambda_i, min_lambda_ms, max_lambda_ms)
interval_i = [offset_i - lambda_i, offset_i + lambda_i]
```

Defaults:

| Parameter | Default | Where set |
| --- | --- | --- |
| stratum_allowance_ms | 2.0 ms per stratum hop above stratum 1 | [NtpFilters] ConsensusStratumAllowanceMs, 0 to 1000 ms |
| min_lambda_ms | 0.5 ms | Fixed in NtpConsensusSettings; not an INI key |
| max_lambda_ms | 1000.0 ms | Fixed in NtpConsensusSettings; not an INI key |
| min_sources | 3 | [NtpFilters] ConsensusMinSources, 2 to 5 |
| jitter_ms | Per-source streaming mean absolute delay change | Client jitter window, [NtpFilters] JitterWindowSamples |

Sources with non-finite offset, delay, or jitter, negative delay, or negative jitter are skipped. The delays and jitter are measurements, not full NTP root-distance bounds. A larger lambda makes a source's interval wider and its weight smaller.

## Step 3: Marzullo-style overlap and majority

The implementation sorts the interval endpoints, examines every gap between consecutive distinct endpoints, and counts intervals covering the gap midpoint. The winning gap is the one with the most covering intervals. If counts tie, the wider gap wins; if those tie, the earlier (lower) gap wins, because endpoints are sorted and the update is strict. The scan skips zero-width duplicate-endpoint gaps, so intervals that touch only at a single point do not by themselves form a region.

A majority of the fresh usable references must agree:

```text
majority_needed = floor(n / 2) + 1
valid = best_overlap_count >= majority_needed
```

If n is at least min_sources but no overlap reaches that majority, the result is NoConsensus. With three fresh references, two agreeing references can exclude a third falseticker, but all three must satisfy the source count first.

```mermaid
flowchart LR
  S["Fresh usable sources n"] --> M{"n at least min_sources?"}
  M -->|No| INS["InsufficientSources: no consensus offset"]
  M -->|Yes| OV["Find region covered by the most intervals"]
  OV --> MAJ{"Best count at least floor n/2 + 1?"}
  MAJ -->|No| NO["NoConsensus: falsetickers unresolved; no clock write"]
  MAJ -->|Yes| OK["Ok: mark truechimers intersecting the winning region"]
  OK --> W["Weighted offset = sum offset/lambda divided by sum 1/lambda"]
```

Truechimer membership is tested by whether a source's interval intersects the winning overlap region (closed-interval epsilon 1e-9), not by a separate per-source state. Falsetickers retain their per-input false flag and become “no consensus” in the dialog. On a NoConsensus verdict no source is a truechimer, so every fresh reference gets that label. The winning offset is the lambda-inverse weighted mean of the truechimers, so tighter, lower-jitter references dominate.

### Worked example

Using default settings and three fresh sources:

| Source | Offset | Delay | Jitter | Stratum | Lambda | Interval | Weight 1/lambda |
| --- | ---: | ---: | ---: | ---: | ---: | --- | ---: |
| A | 1.00 ms | 2.00 ms | 0.10 ms | 2 | 3.10 ms | −2.10 .. 4.10 ms | 0.32258 |
| B | 1.05 ms | 2.20 ms | 0.12 ms | 2 | 3.22 ms | −2.17 .. 4.27 ms | 0.31056 |
| C | 0.95 ms | 1.80 ms | 0.08 ms | 3 | 4.98 ms | −4.03 .. 5.93 ms | 0.20080 |

All three overlap on −2.10 .. 4.10 ms. The majority needed is 2 and the best agreement is 3. The combined offset is 1.00658 ms (sum of weighted offsets divided by sum of weights). The stratum allowance is why the deeper, noisier source has a much wider interval and a smaller weight.

## Step 4: when consensus changes the clock

Consensus status alone does not write the clock. In worker_main, the application block runs only when config.sync is true and the just-completed query result is NtpQueryStatus::Ok. The sync minimum interval (default 1000 ms, [NtpFilters] SyncMinIntervalMs) is also checked.

| Consensus result | NTP clock behaviour when config.sync is true |
| --- | --- |
| Ok | correction = combined offset − target offset. Write SetSystemTime(correction) if this is the first sync or abs(correction) is at least NTP sync deadband (default 0.25 ms). A successful write resets the minimum-interval timer. |
| InsufficientSources | No consensus write. If the current Ok query is from server 1, its slot updated, and the interval allows, use the primary-only standby median path. |
| NoConsensus | Never write the clock. A primary sample cannot bypass the majority failure. |

config.sync is false while the GPSDO owns the clock, so none of those writes occur in GPSDO mode even if the verdict is Ok. It is also false when Auto-sync clock is off; evaluated verdict lines carry the **(monitoring only)** suffix whenever config.sync is false. See [GPSDO system time + NTP consensus](GPSDO-System-Time-and-NTP-Consensus.md).

### Primary-only standby details

Standby is used when consensus status is InsufficientSources and the just-arrived Ok result is from server 1 with an updated slot. The primary offset goes into a rolling 15-sample buffer. Once at least N samples are available (default 3, configured by [SyncSettings] NtpMedianSamples), the worker takes their median and applies correction = median − target under the same deadband/first-sync rule. After a successful write, the buffer is cleared. Rejected or failed primary queries do not enter this buffer because the slot-update condition is required.

### Server dialog labels

- **OK** — the reference's current display-gated sample is usable and it was not excluded by the latest consensus.
- **no consensus** — when the verdict is Ok, the reference has a fresh slot but falls outside the majority overlap as a falseticker. When the verdict is NoConsensus, all fresh references receive this label because none is a truechimer.
- **outlier ignored** — the newest reply failed the dialog/history gate; the previous usable offset and delay remain visible for comparison.
- **Consensus verdict line** — shows combined offset and overlap when Ok, the best agreement versus majority when NoConsensus, or standby with configured/fresh counts when insufficient. Evaluated verdict lines carry **(monitoring only)** whenever config.sync is false: Auto-sync is off, or the GPSDO owns the clock.

## What this is not

- It is **not NTP authentication**. A majority of spoofed sources can outvote truthful ones; use trusted LAN/ISP sources and understand the trust boundary.
- It is **not a full RFC 5905 implementation**. Root delay, root dispersion, leap indicators beyond validity checks, reference IDs, and full selection algorithms are not tracked. The error radius is a simplified delay/jitter/stratum heuristic.
- It is **not the GPSDO calibration source**. The consensus does not feed pulse-latency learning.
- It is **not available as a multi-reference CLI mode**. The CLI queries one server and has no consensus scheduler.

## Tests

tests/ntp_consensus_tests.cpp covers insufficient sources, agreeing sources, falseticker rejection, no-majority camps, majority-of-five voting, inverse-lambda weighting, lambda scaling and clamping, high-stratum allowances, non-finite input skipping, point-touching intervals, a lowered min_sources, and null/empty safety. The build script compiles and runs this offline test program.
