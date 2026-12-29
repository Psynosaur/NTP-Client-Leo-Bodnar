#pragma once

// RFC 5905-style multi-reference time consensus.
//
// Every fresh NTP reference proposes a correctness interval
// [offset - lambda, offset + lambda], where lambda approximates the source
// error bound (half the measured round-trip delay, the recent jitter, and a
// per-hop stratum allowance; full NTP root dispersion is not tracked). A
// Marzullo-style sweep finds the region covered by the most references; a
// source whose interval does not intersect that region is a falseticker.
// When a majority of the fresh references agree, the surviving truechimers
// are combined with weights proportional to 1/lambda and that single
// combined offset is the only value allowed to steer the clock. Pure math
// only, so it can be tested offline.

#include <cstdint>

constexpr int NTP_CONSENSUS_MAX_SOURCES = 5;

struct NtpConsensusSettings
{
    int min_sources = 3;                    // fresh references needed before consensus is used
    double stratum_allowance_ms = 2.0;      // error-bound allowance added per stratum hop
    double min_lambda_ms = 0.5;             // floor for a source error bound
    double max_lambda_ms = 1000.0;          // cap for a source error bound
};

struct NtpConsensusSource
{
    double offset_ms = 0.0;   // measured offset: add this to the local clock
    double delay_ms = 0.0;    // round-trip delay, server processing removed
    double jitter_ms = 0.0;   // recent delay jitter
    unsigned stratum = 0;
};

enum class NtpConsensusStatus
{
    InsufficientSources = 0,  // fewer fresh references than min_sources
    NoConsensus,              // no majority overlap: falsetickers, do not sync
    Ok,                       // majority reached; combine the truechimers
};

struct NtpConsensusResult
{
    NtpConsensusStatus status = NtpConsensusStatus::InsufficientSources;
    double offset_ms = 0.0;                     // weighted truechimer offset (valid when Ok)
    double consensus_low_ms = 0.0;              // max-overlap region (valid when Ok)
    double consensus_high_ms = 0.0;
    int truechimer_count = 0;
    int source_count = 0;                       // fresh, finite sources considered
    int majority_needed = 0;
    int best_agreement = 0;                     // most references covering any region
    bool truechimer[NTP_CONSENSUS_MAX_SOURCES] = {}; // per input index
};

// Error-bound radius for one source: delay/2 + jitter + stratum allowance,
// clamped to [min_lambda_ms, max_lambda_ms].
double ntp_consensus_lambda_ms(const NtpConsensusSource& source,
                               const NtpConsensusSettings& settings = NtpConsensusSettings{}) noexcept;

// Marzullo intersection plus weighted combination. sources must hold at most
// NTP_CONSENSUS_MAX_SOURCES entries; non-finite entries are skipped.
NtpConsensusResult ntp_compute_consensus(const NtpConsensusSource* sources, int count,
                                         const NtpConsensusSettings& settings = NtpConsensusSettings{}) noexcept;