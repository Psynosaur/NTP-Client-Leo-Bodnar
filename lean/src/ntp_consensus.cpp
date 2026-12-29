#include "ntp_consensus.h"

#include <algorithm>
#include <cmath>

namespace
{
// Closed-interval intersection tolerance so touching regions still count.
constexpr double kConsensusEpsilonMs = 1e-9;

double clamp_lambda(double lambda, const NtpConsensusSettings& settings) noexcept
{
    if (!std::isfinite(lambda))
        lambda = settings.min_lambda_ms;
    double low = settings.min_lambda_ms;
    double high = settings.max_lambda_ms;
    if (!std::isfinite(low) || low < 0.0)
        low = 0.5;
    if (!std::isfinite(high) || high < low)
        high = low;
    return std::clamp(lambda, low, high);
}
} // namespace

double ntp_consensus_lambda_ms(const NtpConsensusSource& source,
                               const NtpConsensusSettings& settings) noexcept
{
    double lambda = 0.5 * source.delay_ms + source.jitter_ms;
    if (source.stratum > 1)
        lambda += settings.stratum_allowance_ms *
                  static_cast<double>(source.stratum - 1);
    return clamp_lambda(lambda, settings);
}

NtpConsensusResult ntp_compute_consensus(const NtpConsensusSource* sources, int count,
                                         const NtpConsensusSettings& settings) noexcept
{
    NtpConsensusResult result;
    if (sources == nullptr)
        return result;
    count = std::clamp(count, 0, NTP_CONSENSUS_MAX_SOURCES);
    int min_sources = std::clamp(settings.min_sources, 2, NTP_CONSENSUS_MAX_SOURCES);
    if (count < min_sources)
        return result;

    // Correctness intervals. Sources with non-finite measurements are
    // skipped; they can never be truechimers.
    double low[NTP_CONSENSUS_MAX_SOURCES] = {};
    double high[NTP_CONSENSUS_MAX_SOURCES] = {};
    bool usable[NTP_CONSENSUS_MAX_SOURCES] = {};
    int usable_count = 0;
    for (int i = 0; i < count; ++i)
    {
        if (!std::isfinite(sources[i].offset_ms) || !std::isfinite(sources[i].delay_ms) ||
            !std::isfinite(sources[i].jitter_ms) || sources[i].delay_ms < 0.0 ||
            sources[i].jitter_ms < 0.0)
            continue;
        const double lambda = ntp_consensus_lambda_ms(sources[i], settings);
        low[i] = sources[i].offset_ms - lambda;
        high[i] = sources[i].offset_ms + lambda;
        usable[i] = true;
        ++usable_count;
    }
    result.source_count = usable_count;
    if (usable_count < min_sources)
        return result;

    // Marzullo sweep: sort the interval endpoints and count how many sources
    // cover each gap between consecutive endpoints. The consensus region is
    // the gap covered by the most sources; ties prefer the wider region and
    // then the lower one so the choice stays deterministic.
    double points[2 * NTP_CONSENSUS_MAX_SOURCES] = {};
    int point_count = 0;
    for (int i = 0; i < count; ++i)
    {
        if (!usable[i])
            continue;
        points[point_count++] = low[i];
        points[point_count++] = high[i];
    }
    // Small insertion sort: at most 2*NTP_CONSENSUS_MAX_SOURCES endpoints, and
    // it keeps GCC's -Warray-bounds from misreading the inlined std::sort.
    for (int a = 1; a < point_count; ++a)
    {
        const double value = points[a];
        int b = a - 1;
        while (b >= 0 && points[b] > value)
        {
            points[b + 1] = points[b];
            --b;
        }
        points[b + 1] = value;
    }

    int best_count = 0;
    double best_low = 0.0;
    double best_high = 0.0;
    for (int p = 0; p + 1 < point_count; ++p)
    {
        if (points[p + 1] <= points[p])
            continue; // duplicate endpoint
        const double mid = 0.5 * (points[p] + points[p + 1]);
        int cover = 0;
        for (int i = 0; i < count; ++i)
        {
            if (usable[i] && low[i] <= mid && mid <= high[i])
                ++cover;
        }
        const double width = points[p + 1] - points[p];
        if (cover > best_count ||
            (cover == best_count && cover > 0 && width > best_high - best_low))
        {
            best_count = cover;
            best_low = points[p];
            best_high = points[p + 1];
        }
    }

    // RFC 5905 behavior: a majority of the fresh references must agree.
    const int majority = usable_count / 2 + 1;
    result.majority_needed = majority;
    result.best_agreement = best_count;
    if (best_count < majority)
    {
        result.status = NtpConsensusStatus::NoConsensus;
        return result;
    }

    // Combine the truechimers: weight every survivor by 1/lambda so closer,
    // lower-jitter references dominate the single combined offset.
    double weight_sum = 0.0;
    double weighted_offset = 0.0;
    int truechimer_count = 0;
    for (int i = 0; i < count; ++i)
    {
        if (!usable[i])
            continue;
        const bool member = low[i] <= best_high + kConsensusEpsilonMs &&
                            high[i] >= best_low - kConsensusEpsilonMs;
        result.truechimer[i] = member;
        if (!member)
            continue;
        ++truechimer_count;
        const double weight = 1.0 / ntp_consensus_lambda_ms(sources[i], settings);
        weight_sum += weight;
        weighted_offset += weight * sources[i].offset_ms;
    }

    result.status = NtpConsensusStatus::Ok;
    result.truechimer_count = truechimer_count;
    result.consensus_low_ms = best_low;
    result.consensus_high_ms = best_high;
    result.offset_ms = weight_sum > 0.0 ? weighted_offset / weight_sum : 0.0;
    return result;
}