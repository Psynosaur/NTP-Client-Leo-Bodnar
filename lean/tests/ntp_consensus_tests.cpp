// Offline tests for the RFC 5905-style multi-reference consensus math.
#include "../src/ntp_consensus.h"

#include <cmath>
#include <cstdio>

namespace
{
int g_failures = 0;
int g_passes = 0;

void check(bool condition, const char* name)
{
    if (condition)
    {
        ++g_passes;
        std::printf("[PASS] %s\n", name);
    }
    else
    {
        ++g_failures;
        std::printf("[FAIL] %s\n", name);
    }
}

NtpConsensusSource source(double offset_ms, double delay_ms, double jitter_ms, unsigned stratum)
{
    NtpConsensusSource s;
    s.offset_ms = offset_ms;
    s.delay_ms = delay_ms;
    s.jitter_ms = jitter_ms;
    s.stratum = stratum;
    return s;
}

} // namespace

int main()
{
    const NtpConsensusSettings defaults;

    {
        // Fewer fresh references than the consensus minimum: no consensus at all.
        const NtpConsensusSource sources[2] = { source(1.0, 2.0, 0.1, 2), source(1.1, 2.0, 0.1, 2) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 2);
        check(result.status == NtpConsensusStatus::InsufficientSources &&
              result.source_count == 0 && result.truechimer_count == 0,
              "two sources below the minimum are insufficient");
    }

    {
        // Three agreeing references reach consensus and combine to their average.
        const NtpConsensusSource sources[3] = {
            source(1.00, 2.0, 0.10, 2), source(1.05, 2.2, 0.12, 2), source(0.95, 1.8, 0.08, 3) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 3);
        check(result.status == NtpConsensusStatus::Ok && result.truechimer_count == 3 &&
              result.majority_needed == 2 && std::fabs(result.offset_ms - 1.0) < 0.05 &&
              result.consensus_low_ms <= 0.95 && result.consensus_high_ms >= 1.05,
              "three agreeing references combine to the consensus offset");
    }

    {
        // A reference far outside the overlap is a falseticker and is excluded.
        const NtpConsensusSource sources[3] = {
            source(1.00, 2.0, 0.10, 2), source(1.05, 2.0, 0.10, 2), source(900.0, 2.0, 0.10, 2) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 3);
        check(result.status == NtpConsensusStatus::Ok && result.truechimer_count == 2 &&
              result.truechimer[0] && result.truechimer[1] && !result.truechimer[2] &&
              std::fabs(result.offset_ms - 1.025) < 0.01,
              "the outlier reference is rejected as a falseticker");
    }

    {
        // Two versus two disjoint camps: no majority, so no consensus.
        const NtpConsensusSource sources[4] = {
            source(-500.0, 2.0, 0.1, 2), source(-500.2, 2.0, 0.1, 2),
            source(500.0, 2.0, 0.1, 2), source(500.1, 2.0, 0.1, 2) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 4);
        check(result.status == NtpConsensusStatus::NoConsensus &&
              result.best_agreement == 2 && result.majority_needed == 3 &&
              !result.truechimer[0] && !result.truechimer[3] && result.offset_ms == 0.0,
              "two disjoint camps produce no consensus");
    }

    {
        // Three of five references agree: consensus with the agreeing majority.
        const NtpConsensusSource sources[5] = {
            source(0.0, 2.0, 0.1, 2), source(0.1, 2.0, 0.1, 2), source(-0.1, 2.0, 0.1, 2),
            source(200.0, 2.0, 0.1, 2), source(200.0, 2.0, 0.1, 2) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 5);
        check(result.status == NtpConsensusStatus::Ok && result.truechimer_count == 3 &&
              result.majority_needed == 3 && std::fabs(result.offset_ms) < 0.1 &&
              !result.truechimer[3] && !result.truechimer[4],
              "a majority of five rejects the two outliers");
    }

    {
        // Weighting: the tight (low error bound) source dominates the combined offset.
        // A: lambda = 1 + 2 = 3. B: lambda = 60 + 4 = 64. Combined ~= 12/64 / (1/3 + 1/64) = 0.537.
        const NtpConsensusSource sources[2] = { source(0.0, 2.0, 0.0, 2), source(12.0, 120.0, 0.0, 3) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 2,
                                                                NtpConsensusSettings{2});
        check(result.status == NtpConsensusStatus::Ok && result.offset_ms > 0.0 &&
              result.offset_ms < 3.0 && std::fabs(result.offset_ms - 0.5373) < 0.01,
              "the tighter reference dominates the weighted combination");
    }

    {
        // Error bound: delay/2 + jitter + per-hop stratum allowance, with floor and cap.
        const NtpConsensusSource tight = source(0.0, 0.0, 0.0, 1);
        const NtpConsensusSource lan = source(0.0, 2.0, 0.2, 2);
        const NtpConsensusSource deep = source(0.0, 2.0, 0.2, 8);
        const NtpConsensusSource huge = source(0.0, 100000.0, 0.0, 2);
        check(std::fabs(ntp_consensus_lambda_ms(tight) - defaults.min_lambda_ms) < 1e-12 &&
              std::fabs(ntp_consensus_lambda_ms(lan) - 3.2) < 1e-12 &&
              std::fabs(ntp_consensus_lambda_ms(deep) - 15.2) < 1e-12 &&
              std::fabs(ntp_consensus_lambda_ms(huge) - defaults.max_lambda_ms) < 1e-12,
              "lambda scales with delay, jitter and stratum, and is floored/capped");
    }

    {
        // A high-stratum source has a wide error bound and stays in the consensus.
        const NtpConsensusSource sources[3] = {
            source(0.0, 2.0, 0.0, 2), source(0.0, 2.0, 0.0, 2), source(8.0, 2.0, 0.0, 15) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 3);
        check(result.status == NtpConsensusStatus::Ok && result.truechimer_count == 3 &&
              result.offset_ms > 0.0 && result.offset_ms < 1.0,
              "the stratum allowance keeps a coarse reference in the vote");
    }

    {
        // Non-finite measurements are skipped instead of poisoning the vote.
        NtpConsensusSource bad = source(0.0, 0.0, 0.0, 2);
        bad.offset_ms = std::nan("");
        const NtpConsensusSource sources[3] = {
            source(1.0, 2.0, 0.1, 2), source(1.05, 2.0, 0.1, 2), bad };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 3);
        check(result.status == NtpConsensusStatus::InsufficientSources &&
              result.source_count == 2,
              "a non-finite source is skipped and leaves too few votes");
    }

    {
        // Identical references: consensus exactly at their offset.
        const NtpConsensusSource sources[3] = {
            source(5.0, 2.0, 0.0, 2), source(5.0, 2.0, 0.0, 2), source(5.0, 2.0, 0.0, 2) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 3);
        check(result.status == NtpConsensusStatus::Ok && result.truechimer_count == 3 &&
              std::fabs(result.offset_ms - 5.0) < 1e-12 &&
              std::fabs(result.consensus_low_ms - 2.0) < 1e-12 &&
              std::fabs(result.consensus_high_ms - 8.0) < 1e-12,
              "identical references combine exactly");
    }

    {
        // Intervals that only touch at a point do not form a consensus.
        const NtpConsensusSettings settings{2};
        const NtpConsensusSource sources[2] = { source(0.5, 1.0, 0.0, 1), source(1.5, 1.0, 0.0, 1) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 2, settings);
        check(result.status == NtpConsensusStatus::NoConsensus && result.best_agreement == 1,
              "point-touching intervals do not reach consensus");
    }

    {
        // With min_sources lowered to 2, two agreeing references are enough.
        const NtpConsensusSettings settings{2};
        const NtpConsensusSource sources[2] = { source(5.0, 2.0, 0.0, 2), source(5.1, 2.0, 0.0, 2) };
        const NtpConsensusResult result = ntp_compute_consensus(sources, 2, settings);
        check(result.status == NtpConsensusStatus::Ok && result.truechimer_count == 2 &&
              std::fabs(result.offset_ms - 5.05) < 0.01,
              "two references suffice when min_sources is lowered");
    }

    {
        // Null input and empty lists stay safe.
        check(ntp_compute_consensus(nullptr, 3).status == NtpConsensusStatus::InsufficientSources &&
              ntp_compute_consensus(nullptr, 0).status == NtpConsensusStatus::InsufficientSources,
              "null and empty inputs are handled");
    }

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}