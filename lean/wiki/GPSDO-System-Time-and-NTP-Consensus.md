# GPSDO system time + NTP consensus: exact control flow

This page answers the narrow but important question: **how does the GPSDO path set our system time, and what is the NTP server consensus doing while it does so?** It describes the current source in src/gui.cpp, src/ntp_consensus.cpp, src/gpsdo.cpp, src/clock_steer.cpp, and src/ntp_core.cpp.

## Short answer

1. **There are two possible clock owners, and only one is enabled for a run.**
   - When GPSDO sync is selected, the NTP worker is given config.sync = false. It may still query every configured NTP server and display a consensus, but it never calls the Windows clock setter.
   - The GPSDO monitor owns the clock only when all three are true: **Auto-sync clock** is checked, **Use GPSDO time pulse** is checked, and a Mini is connected at START.
2. **The NTP consensus is not an input to GPSDO steering.** GPSDO steering does not read the combined consensus offset, truechimer list, or consensus interval.
3. **The only live NTP-to-GPSDO timing link is calibration from server 1.** If server 1 supplies a reply accepted by the primary display/history gates while the GPSDO is connected and its pulse offset is fresh, the GUI learns pulse latency as primary NTP offset minus the filtered raw pulse offset. The median of those observations is stored per device serial.
4. **GPSDO steering uses filtered TIM-TP pulse offsets, not NTP offsets.** Correction = filtered raw pulse offset + learned or manual latency − target offset. It then returns either one direct SetSystemTime step or a SetSystemTimeAdjustmentPrecise rate trim, depending on mode and error size.
5. **No consensus means no NTP clock write, but it does not block GPSDO steering.** With GPSDO selected, the NTP consensus is simply monitoring.

## 1. Clock ownership at START

The effective booleans are:

```text
auto_sync  = Auto-sync clock checkbox
gpsdo_sync = auto_sync AND GPSDO connected AND Use GPSDO time pulse checkbox
ntp_enabled = at least one configured NTP server
shared_config.sync = auto_sync AND NOT gpsdo_sync
g_gpsdo_clock_sync = gpsdo_sync
```

| Auto-sync | GPSDO connected and checked | NTP server list | NTP worker writes clock | GPSDO writes clock | Consensus role | Pulse calibration |
| --- | --- | --- | --- | --- | --- | --- |
| No | Either | At least one | No | No | Display / verdict only | Can still learn from server 1 if NTP is running, GPSDO is connected, and its pulse is fresh |
| No | Either | Blank | Run does not start | No | None | None |
| Yes | No | At least one | Yes, according to the NTP rules below | No | Controls the write when Ok; standby primary fallback when InsufficientSources | Server 1 can learn latency |
| Yes | No | Blank | Run does not start | No | None | None |
| Yes | Yes | Blank | NTP worker waits for NTP enable | Yes | None or not evaluated | Saved, manual, or zero latency |
| Yes | Yes | At least one | No | Yes | Computed for display, marked **(monitoring only)** | Learns from server 1 only |

A blank server is therefore accepted only when the run will be GPSDO-driven. The START validation rejects the combination “no NTP server and gpsdo_sync false,” including the case where Auto-sync is off and the GPSDO checkbox cannot make gpsdo_sync true.

```mermaid
flowchart LR
  START["START clicked"] --> VALID{"NTP server exists OR (Auto-sync AND GPSDO connected AND Use GPSDO checked)?"}
  VALID -->|No| REFUSE["Show warning; run does not start"]
  VALID -->|Yes| AUTO{"Auto-sync clock checked?"}
  AUTO -->|No| MON["No clock owner; NTP monitoring only"]
  AUTO -->|Yes| GPS{"GPSDO connected and Use GPSDO time pulse checked?"}
  GPS -->|Yes| GOWN["GPSDO owns the clock"]
  GPS -->|No| NOWN["NTP worker owns the clock"]
  GOWN --> GSET["config.sync = false; NTP servers may still run for charts and calibration"]
  NOWN --> NSET["config.sync = true; GPSDO clock sync = false"]
```

## 2. Where each signal goes

```mermaid
flowchart LR
  subgraph NTPS["NTP subsystem"]
    R1["Server 1 replies"]
    RX["Servers 2 through 5 replies"]
    GATE["Per-reference delay gates"]
    SLOT["Fresh consensus slots"]
    CON["Marzullo consensus"]
    NTPWRITE["NTP clock writer, enabled only when config.sync"]
    HIST["Primary history: display delay gate plus offset gate"]
    CAL["Pulse-latency calibration"]
  end
  subgraph GD["GPSDO subsystem"]
    HID["HID TIM-TP reports"]
    RAW["Raw pulse offset"]
    MED["Median of N pulse arrivals"]
    CORR["Add latency, subtract target"]
    CTRL["PI rate steering or direct step"]
  end
  CLK["Windows UTC clock"]
  UI["Consensus dialog and status"]
  R1 --> GATE
  RX --> GATE
  GATE --> SLOT
  SLOT --> CON
  CON --> NTPWRITE
  NTPWRITE -->|"only when GPSDO sync is off"| CLK
  CON -.->|"always shown in the experimental GUI"| UI
  R1 -.->|"server 1 sample"| HIST
  HIST -->|"accepted only"| CAL
  CAL -.->|"latency per serial"| CORR
  HID --> RAW
  RAW --> MED
  MED --> CORR
  CORR --> CTRL
  CTRL -->|"only when gpsdo clock sync is on"| CLK
```

The key separation is visible in the lower two paths: consensus feeds the NTP writer and the verdict UI; calibration feeds the GPSDO correction. The paths meet only at the Windows clock, where only one writer is enabled.

## 3. NTP consensus path, when the NTP worker owns the clock

### Step by step

1. **Poll each reference when due.** Up to five ordered references have independent due times and configured intervals. The single worker polls one due reference at a time over UDP/123.
2. **Validate and measure the reply.** src/ntp_core.cpp validates the 48-byte NTPv4 header, mode, version, originate timestamp, stratum, and timestamps, then computes offset, network delay, and streaming jitter.
3. **Gate delays and update a fresh slot.**
   - Server 1 (primary) uses the stricter clock-sync delay gate (default window 15, warm-up 4, early limit 10 ms, minimum 4 ms, multiplier 3).
   - Servers 2 through 5 use the display delay gate (default window 15, warm-up 4, early limit 10 ms, minimum 5 ms, multiplier 4) and a more permissive warm-up rule so higher-latency Internet references can establish a baseline.
   - A passing reply replaces that reference's slot offset, delay, jitter, stratum, and arrival tick. A failing reply leaves the previous slot intact.
4. **Build the fresh set.** A slot participates while it is at most clamp(2 × its poll interval, 120 s, 600 s) old. Stale slots are dropped from this consensus evaluation. If the primary failed and its prior slot is still fresh, it remains a vote until it ages out.
5. **Compute consensus over the fresh usable sources.** Every fresh source proposes a correctness interval offset ± lambda; lambda = clamp(0.5 × delay + jitter + stratum_allowance × max(stratum − 1, 0), 0.5 ms, 1000 ms). Default stratum allowance is 2 ms.
6. **Require a majority overlap.** A Marzullo-style endpoint sweep finds the widest region covered by the most intervals. At least floor(n/2) + 1 of the n fresh usable references must agree. At least min_sources fresh usable sources are needed first; default min_sources is 3 and can be set from 2 to 5.
7. **Combine truechimers.** References whose intervals intersect the winning overlap are truechimers; the single combined offset is sum(offset_i / lambda_i) / sum(1 / lambda_i). Falsetickers are marked no consensus and are excluded from the combination. On a NoConsensus verdict every fresh reference is excluded and labelled no consensus.
8. **Apply only when the NTP worker owns the clock.** config.sync must be true, the just-completed query must have returned an NTP Ok result, and the minimum interval since the last successful correction must have elapsed (default 1000 ms).
   - **Consensus Ok:** correction = consensus combined offset − target offset. Apply SetSystemTime(correction) on the first sync or when absolute correction is at least the NTP sync deadband (default 0.25 ms). A successful write starts the minimum-interval timer.
   - **InsufficientSources:** if this result is from server 1 and its slot was just updated, run the primary-only fallback described below.
   - **NoConsensus:** never write the clock, even if server 1 has a plausible sample.

```mermaid
flowchart LR
  A["A due NTP query completes"] --> B{"Query result is Ok?"}
  B -->|No| B1["Record reference failure; consensus may still be recomputed from fresh old slots"]
  B -->|Yes| C["Compute offset, delay, jitter, stratum"]
  C --> D["Append delay to this reference's gate window"]
  D --> E{"Delay gate passes?"}
  E -->|No| E1["Keep previous slot unchanged"]
  E -->|Yes| F["Update slot measurements and arrival tick"]
  B1 --> G["Drop slots older than clamp 2x interval, 120 s, 600 s"]
  E1 --> G
  F --> G
  G --> H{"Fresh usable count at least min_sources?"}
  H -->|No| I["InsufficientSources"]
  H -->|Yes| J["Compute lambda and offset +/- lambda for each source"]
  J --> K["Marzullo sweep finds maximum-overlap region"]
  K --> L{"Overlap count at least floor n/2 + 1?"}
  L -->|No| M["NoConsensus: no NTP clock write"]
  L -->|Yes| N["Ok: weighted combine truechimers"]
  N --> O{"config.sync AND query Ok AND sync interval elapsed?"}
  O -->|No| Q["No NTP clock write"]
  O -->|Yes| R["correction = consensus offset - target"]
  R --> S{"First sync OR abs(correction) at least NTP deadband?"}
  S -->|No| Q
  S -->|Yes| T["SetSystemTime(correction); then start interval timer"]
  I --> U["Primary fallback check, separately"]
```

### Primary-only fallback (consensus standby)

Fallback is allowed only when all of these are true: consensus status is InsufficientSources, the result that just arrived came from server 1, its slot passed the sync delay gate, config.sync is true, and the sync minimum interval has elapsed. The worker appends the primary raw reply offset to a 15-sample ring, takes the median of the last N samples (default N = 3), and computes correction = median − target. It applies the same first-sync/deadband check, writes with SetSystemTime, and on success clears the offset ring. NoConsensus never enters this fallback. If enough references are configured but too few are fresh, the UI labels this state “consensus standby.”

```mermaid
flowchart LR
  A["Consensus status is InsufficientSources"] --> B{"Just-arrived Ok result is server 1 AND its slot updated AND config.sync AND interval elapsed?"}
  B -->|No| Z["No NTP clock write"]
  B -->|Yes| C["Push primary offset into 15-sample ring"]
  C --> D["Median of last N samples, default 3"]
  D --> E["correction = median - target"]
  E --> F{"First sync OR abs(correction) at least NTP deadband?"}
  F -->|No| Z
  F -->|Yes| G["SetSystemTime(correction)"]
  G -->|"on success"| H["Mark synced; clear offset ring; start interval timer"]
```

### What the consensus threshold means for setup

- With one or two fresh references, the default system is in standby: the primary leads alone, and only when its own reply is fresh.
- With three or more fresh references, the weighted majority result replaces the primary-only correction. If those references disagree without a majority, clock correction stops until they agree again.
- min_sources is configurable in [NtpFilters] as ConsensusMinSources from 2 to 5. The majority threshold inside a given evaluation is always floor(n/2) + 1 for that evaluation's fresh usable count. See [NTP consensus](NTP-Consensus.md) for the full math and examples.

## 4. GPSDO path, when the GPSDO owns the clock

### Step by step

1. **Read TIM-TP over HID.** The GPSDO monitor finds the Leo Bodnar Mini, enables the volatile UBX streams, and polls the time-pulse message on its 200 ms loop. TIM-TP is delivered through the vendor HID input stream.
2. **Decode the pulse epoch.** src/gpsdo.cpp reads TOW milliseconds, fractional sub-millisecond, signed qErr, GPS week, and flags. When the time base is GNSS time it subtracts the fixed 18 s GPS−UTC offset; a UTC time base is not shifted. Invalid UTC availability or an out-of-range TOW marks UTC invalid; the pulse is not used for steering.
3. **Timestamp receipt and compute a raw offset.** On processing the report, the monitor stores host UTC receipt time from GetSystemTimePreciseAsFileTime/GetSystemTimeAsFileTime. raw_ms = (pulse.utc_unix_ns − host_receipt_unix_ns) / 1,000,000. A late USB delivery makes this value more negative, which is why calibration is needed.
4. **Require freshness and a valid solution.** Steering requires connected, fix_ok, utc_valid, pulse.valid, pulse.utc_valid, a nonzero sane receipt time, and a receipt age below GPSDO pulse freshness (default 2000 ms).
5. **Filter the pulse stream.** The monitor feeds valid raw pulse offsets into a rolling window of N (default 15, range 3 to 64). Each time N observations are available, it takes their median, clears that steering-side buffer, and evaluates one correction. The UI has a separate instance of the same median filter for display and calibration.
6. **Calibrate and target.** correction = filtered raw pulse offset + latency − target offset. Latency comes from the per-serial INI calibration, or from manual latency when auto-calibration is off, or zero when nothing has been learned. Positive correction means the PC is behind the reference.
7. **Choose direct step or rate steering.**
   - If smooth rate steering is on and both precise clock APIs are available, call the PI controller.
   - If absolute correction is at least the GPSDO step threshold (default 25 ms), request one direct SetSystemTime(correction) and leave the learned integral unchanged.
   - Otherwise run one PI update; write SetSystemTimeAdjustmentPrecise using the reciprocal ticks-per-second conversion. Inside the phase deadband (default 0.5 ms), the proportional term is zero and the integrator is held, while the existing learned rate continues to be applied.
   - If smooth rate steering is off, or the precise API is unavailable, use direct steps: apply SetSystemTime(correction) on the first application or when absolute correction is at least the GPSDO steering deadband; otherwise skip the write.
8. **Write with the right privilege.** Every clock operation enables SE_SYSTEMTIME_NAME in a scoped guard and restores the prior token state. Elevation without enabling the privilege is not enough.

```mermaid
flowchart LR
  DEV["Valid connected TIM-TP report"] --> RAW["raw_ms = pulse UTC - host receipt time, in ms"]
  RAW --> MED["Rolling median of N pulse arrivals, default 15"]
  MED --> CORR["correction = median + latency - target"]
  CORR --> MODE{"Smooth rate steering selected AND precise clock API available?"}
  MODE -->|Yes| STEP{"abs(correction) at least step threshold, default 25 ms?"}
  STEP -->|Yes| DIRECT["SetSystemTime(correction)"]
  STEP -->|No| PI["PI update, deadband default 0.5 ms, time constant default 90 s"]
  PI --> TICKS["desired raw ticks = round(increment / (1 + ppm / 1e6))"]
  TICKS --> PRECISE["SetSystemTimeAdjustmentPrecise(desired, FALSE)"]
  MODE -->|No| DSTEP{"First direct apply OR abs(correction) at least GPSDO deadband?"}
  DSTEP -->|Yes| DIRECT2["SetSystemTime(correction)"]
  DSTEP -->|No| HOLD["No clock write"]
```

### The PI controller in exact terms

For a PI update with phase error e in milliseconds, elapsed time dt in seconds since the previous controller update, phase time constant Tc (default 90 s), maximum adjustment M (default 100 ppm), and deadband d (default 0.5 ms):

```text
Kp = 1000 / Tc                    (ppm per ms)
e_gated = 0 if abs(e) < d, otherwise e
integral_time = 4 * Tc

if e_gated != 0 and 0 < dt <= 120 s:
    I = clamp(I + Kp * e_gated * dt / integral_time, -M, +M)

adjustment_ppm = clamp(I + Kp * e_gated, -M, +M)
raw_ticks = round(increment / (1 + adjustment_ppm / 1e6))
effective_ppm = (increment / raw_ticks - 1) * 1e6
```

A step request updates the controller timestamp but not the integral. A gap longer than 120 s freezes integration, preventing a sleeping or disconnected device from winding up the integrator in one update. A positive requested ppm speeds the clock up: the raw ticks-per-second value is made smaller because Windows defines that value reciprocally to clock speed. The effective displayed ppm is computed from the actual rounded ticks value.

## 5. Calibration: the only live NTP-to-GPSDO timing link

Calibration runs on the GUI thread while it handles an accepted primary NTP result. It does not use the consensus, servers 2 through 5, the NTP target offset, or a clock write.

```mermaid
flowchart LR
  NTP1["NTP server 1 reply"] --> HIST["Primary append_history: display delay gate plus offset gate"]
  HIST --> ACC{"Accepted?"}
  ACC -->|No| STOP["No calibration update"]
  ACC -->|Yes| CALC["candidate latency = sample.offset_ms - UI filtered raw pulse offset"]
  PULSE["Latest fresh UI pulse offset, median filtered"] --> CALC
  CALC --> RANGE{"Candidate in 0 to 50 ms?"}
  RANGE -->|No| STOP
  RANGE -->|Yes| RING["Calibration ring, default window 15"]
  RING --> MIN{"Minimum observations reached, default 5?"}
  MIN -->|No| STOP
  MIN -->|Yes| MEDIAN["Median of available candidates"]
  MEDIAN --> STORE["Store atomic latency and per-serial INI; rebase chart offsets"]
```

Details that matter:

- Calibration requires AutoCalibratePulseLatency to be enabled; otherwise the manual latency is used as-is and remains valid even if it is zero.
- It also requires GPSDO connected, a valid pulse offset, a fresh pulse, a nonempty primary history whose latest point is usable, and a latency candidate within 0 to 50 ms.
- The raw pulse value used as the subtrahend is the display/UI filtered median (generated when the GUI handles GpsDoUiMessage), not an unfiltered single sample.
- The calibration window is configurable from 3 to 64; the minimum sample count is clamped to 2..window. The median is recomputed after enough samples, and the INI is saved when the value changes by more than 0.02 ms, after 30 s, or initially.
- The key is the device's printed USB serial when available, including recovery through the USB ancestor chain for firmware 1.20 composite devices. On a serial change, the loaded latency for that serial replaces the previous one and chart history is rebased.
- When the user supplies manual latency or disables auto-calibration, the manual value is marked valid and NTP learning is skipped.

## 6. Exact interleaving

The NTP worker and GPSDO monitor are independent threads. The GUI is the synchronization point for UI-visible state, history, and calibration. Message ordering is asynchronous: a consensus snapshot may be visible before or after the matching last-query ResultMessage is processed.

```mermaid
sequenceDiagram
    autonumber
    participant UI as Main GUI thread
    participant NW as NTP worker
    participant SRV as NTP references 1 through 5
    participant GM as GPSDO monitor
    participant DEV as Leo Bodnar Mini
    participant CLK as Windows UTC clock
    Note over UI,NW: START computes gpsdo_sync and config.sync = auto_sync AND NOT gpsdo_sync
    UI->>NW: Publish servers and config, increment generation
    UI->>GM: Set shared flag g_gpsdo_clock_sync = gpsdo_sync
    loop Each configured reference when its due time arrives
        NW->>SRV: UDP NTP request
        SRV-->>NW: NTP reply
        NW->>NW: Validate and compute offset, delay, jitter, stratum
        NW->>NW: Apply delay gate and update a fresh slot
        NW->>NW: Drop stale slots and compute consensus
        NW-->>UI: Publish consensus snapshot for UI reads
        alt NTP owns clock and consensus is Ok and rate limit allows
            NW->>CLK: SetSystemTime(consensus offset minus target)
        else NTP owns clock and consensus is InsufficientSources and primary slot updated
            NW->>CLK: SetSystemTime(primary median minus target)
        else GPSDO owns clock or consensus is NoConsensus
            NW->>NW: Make no clock write
        end
        NW-->>UI: Post ResultMessage with sample and sync outcome
        UI->>UI: Append history, apply display gates, update chart and status
        UI->>UI: If server 1 sample is accepted, update pulse calibration
    end
    loop While the GPSDO monitor receives fresh valid pulses
        GM->>DEV: Poll TIM-TP on the 200 ms monitor cadence
        DEV-->>GM: UBX TIM-TP report
        GM->>GM: Decode UTC, compute raw offset, timestamp receipt, check freshness
        GM-->>UI: Post GpsDoUiMessage for state, charts, display filter
        Note over GM: After N valid pulse arrivals: median, add latency, subtract target
        alt GPSDO owns clock and smooth rate mode and error below step threshold
            GM->>CLK: SetSystemTimeAdjustmentPrecise(raw ticks)
        else GPSDO owns clock and error at least step threshold
            GM->>CLK: SetSystemTime(correction)
        else GPSDO owns clock in direct-step mode and correction outside deadband
            GM->>CLK: SetSystemTime(correction)
        else GPSDO sync is off
            GM->>GM: Make no clock write
        end
    end
```

## 7. STOP, disconnect, and settings changes

- **STOP and new START:** disable g_gpsdo_clock_sync, invalidate the run generation, and call clock_rate_restore_and_reset. If a rate adjustment was captured and applied, the restore path writes the captured original adjustment and original disabled flag back using the privilege guard, then resets the PI state, active flag, and displayed ppm.
- **GPSDO unplug/disconnect:** the monitor callback sees GPSDO_EVENT_DISCONNECTED and restores/reset the rate loop immediately. Steering resumes only with valid data after reconnection. The steering-side pulse window resets on connect/disconnect or a window change; the GUI display filter also resets after a successful direct step.
- **Rate mode, time constant, or maximum slew change in Sync settings:** the same restore/reset runs, and if GPSDO clock sync is active the displayed sync attempt state is cleared until the next successful pulse window.
- **Pulse filter window change:** resets the GPSDO pulse filter buffers.
- **Calibration window or minimum change:** clears calibration samples and reloads the stored calibration. Turning auto-calibration off switches immediately to manual latency; turning it back on reloads per-serial calibration.
- **A rate restore does not undo previous time steps.** Direct NTP corrections and GPSDO steps already changed UTC; restoring only returns the clock-rate hardware to its pre-steering setting.

## Common misreadings

- **“The consensus calibrates the GPSDO.”** No. Calibration subtracts the filtered pulse offset from the server 1 NTP sample offset. Consensus results never enter that calculation.
- **“Three references are required for GPSDO mode.”** No. The server can be blank. Three is the default threshold for NTP consensus, not GPSDO steering.
- **“NTP server 1 is ignored once Use GPSDO time pulse is set.”** No. It drives the main NTP chart and comparison, and it can auto-learn pulse latency; the NTP worker simply cannot set the clock.
- **“A green consensus verdict means the clock was just set.”** Not while GPSDO owns the clock. The verdict line then ends in **(monitoring only)**, and no NTP SetSystemTime occurs.
- **“The GPSDO path is always a rate trim.”** No. Smooth rate mode still steps once when absolute correction reaches the step threshold, and the non-rate mode is direct-step only.

## Source anchors

| Behaviour | Function or module |
| --- | --- |
| START ownership booleans and config publication | toggle_running in src/gui.cpp |
| NTP worker loop, gates, consensus publication, clock write | worker_main in src/gui.cpp |
| Consensus math | ntp_compute_consensus in src/ntp_consensus.cpp |
| Primary history gating and calibration | append_history and update_gpsdo_pulse_calibration in src/gui.cpp |
| TIM-TP decode and HID polling | gpsdo_parse_timtp and gpsdo_monitor_thread in src/gpsdo.cpp |
| GPSDO pulse filtering and mode choice | gpsdo_monitor_callback in src/gui.cpp |
| PI controller and reciprocal ticks conversion | RateSteerController::update and clock_rate_ticks_for_ppm in src/clock_steer.cpp |
| Precise rate apply and restore | apply_gpsdo_rate_steering and restore_clock_rate_locked in src/gui.cpp |
| Clock write and privilege guard | ntp_set_system_clock and NtpSystemTimePrivilege in src/ntp_core.cpp |

See also [NTP consensus](NTP-Consensus.md), [GPSDO time pulse](GPSDO-Time-Pulse.md), [Configuration](Configuration.md), and [Troubleshooting](Troubleshooting.md).
