// Offline tests for the NTP metric math (no network or clock changes).
#include "../src/ntp_core.h"

#include <cmath>
#include <cstdio>

namespace
{
int g_failures = 0;
int g_passes = 0;

uint64_t shift_ms(uint64_t base, long double milliseconds)
{
    const long double fp_per_ms = 4294967296.0L / 1000.0L;
    const long long delta = static_cast<long long>(std::llround(milliseconds * fp_per_ms));
    const __int128 sum = static_cast<__int128>(base) + static_cast<__int128>(delta);
    return static_cast<uint64_t>(sum);
}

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

void expect_metrics(const char* name, uint64_t t1, uint64_t t2, uint64_t t3, uint64_t t4,
                    double elapsed_ms, double expected_offset, double expected_delay)
{
    double offset = 12345.0;
    double delay = 12345.0;
    const bool ok = ntp_compute_metrics(t1, t2, t3, t4, elapsed_ms, &offset, &delay);
    const bool pass = ok && std::fabs(offset - expected_offset) < 0.002 &&
                      std::fabs(delay - expected_delay) < 0.002;
    if (!pass)
        std::printf("       got ok=%d offset=%.6f delay=%.6f; expected offset=%.6f delay=%.6f\n",
                    ok ? 1 : 0, offset, delay, expected_offset, expected_delay);
    check(pass, name);
}

} // namespace

int main()
{
    const uint64_t base = 0xE000000000000000ULL;

    {
        const uint64_t t1 = base;
        const uint64_t t2 = shift_ms(t1, 10.0L);
        const uint64_t t3 = shift_ms(t2, 1.0L);
        const uint64_t t4 = shift_ms(t1, 21.0L);
        expect_metrics("symmetric path, zero offset", t1, t2, t3, t4, 21.0, 0.0, 20.0);
    }
    {
        const uint64_t t1 = base;
        const uint64_t t2 = shift_ms(t1, 260.0L); // 10 ms path + 250 ms clock offset
        const uint64_t t3 = shift_ms(t2, 1.0L);
        const uint64_t t4 = shift_ms(t1, 21.0L);
        expect_metrics("server ahead by 250 ms", t1, t2, t3, t4, 21.0, 250.0, 20.0);
    }
    {
        const uint64_t t1 = base;
        const uint64_t t2 = shift_ms(t1, -240.0L); // 10 ms path - 250 ms clock offset
        const uint64_t t3 = shift_ms(t2, 1.0L);
        const uint64_t t4 = shift_ms(t1, 21.0L);
        expect_metrics("server behind by 250 ms", t1, t2, t3, t4, 21.0, -250.0, 20.0);
    }
    {
        const uint64_t t1 = base;
        const uint64_t t2 = shift_ms(t1, 280.0L); // 30 ms out + 250 ms offset
        const uint64_t t3 = shift_ms(t2, 2.0L);
        const uint64_t t4 = shift_ms(t1, 40.0L);  // 10 ms back
        expect_metrics("asymmetric path, server processing removed",
                       t1, t2, t3, t4, 40.0, 261.0, 38.0);
    }
    {
        const uint64_t t1 = 0xFFFFFFFFF0000000ULL; // seconds field wraps on this path
        const uint64_t t2 = shift_ms(t1, 260.0L);
        const uint64_t t3 = shift_ms(t2, 1.0L);
        const uint64_t t4 = shift_ms(t1, 21.0L);
        expect_metrics("32-bit NTP seconds wrap", t1, t2, t3, t4, 21.0, 250.0, 20.0);
    }
    {
        const uint64_t t1 = base;
        const uint64_t t2 = shift_ms(t1, 10.0L);
        const uint64_t t3 = shift_ms(t2, -1.0L);
        const uint64_t t4 = shift_ms(t1, 21.0L);
        double offset = 0.0;
        double delay = 0.0;
        check(!ntp_compute_metrics(t1, t2, t3, t4, 21.0, &offset, &delay),
              "reject reply with transmit time before receive time");
    }
    {
        const uint64_t t1 = base;
        const uint64_t t2 = t1;
        const uint64_t t3 = shift_ms(t2, 10.0L);
        const uint64_t t4 = shift_ms(t1, 1.0L);
        double offset = 0.0;
        double delay = 0.0;
        check(!ntp_compute_metrics(t1, t2, t3, t4, 1.0, &offset, &delay),
              "reject negative network delay");
    }
    {
        const uint64_t t1 = base;
        const uint64_t t2 = shift_ms(t1, 10.0L);
        const uint64_t t3 = shift_ms(t2, 5.0L);
        const uint64_t t4 = shift_ms(t1, 15.05L);
        double offset = 0.0;
        double delay = -1.0;
        const bool ok = ntp_compute_metrics(t1, t2, t3, t4, 4.95, &offset, &delay);
        check(ok && delay == 0.0, "clamp sub-millisecond quantization noise to zero delay");
    }
    {
        double offset = 0.0;
        double delay = 0.0;
        check(!ntp_compute_metrics(1, 2, 3, 4, 10.0, nullptr, &delay),
              "reject null output pointer");
        check(!ntp_compute_metrics(1, 2, 3, 4, -1.0, &offset, &delay),
              "reject negative elapsed time");
    }
    {
        const double normal[] = {0.90, 0.92, 0.89, 0.91, 0.93, 0.90};
        check(ntp_delay_passes_filter(normal, 6), "normal NTP delay passes the gate");
        const double spike[] = {0.90, 0.92, 0.89, 0.91, 0.93, 129.0};
        check(!ntp_delay_passes_filter(spike, 6),
              "100+ ms delayed NTP reply is rejected against a 0.9 ms baseline");
        const double small_spike[] = {0.90, 0.90, 0.90, 0.90, 0.90, 20.0};
        check(!ntp_delay_passes_filter(small_spike, 6),
              "20 ms delay is above the 5 ms floor");
        const double early_ok[] = {0.90, 7.0};
        check(ntp_delay_passes_filter(early_ok, 2), "early samples use the 10 ms gate");
        const double early_spike[] = {0.90, 12.0};
        check(!ntp_delay_passes_filter(early_spike, 2),
              "early 12 ms delay is rejected while the baseline is still forming");
        const double wide_baseline[] = {30.0, 31.0, 29.0, 30.0, 31.0, 120.0};
        check(ntp_delay_passes_filter(wide_baseline, 6),
              "a genuinely high-latency path raises the gate to 4 x its median");
        const double wide_spike[] = {30.0, 31.0, 29.0, 30.0, 31.0, 150.0};
        check(!ntp_delay_passes_filter(wide_spike, 6),
              "a 150 ms outlier is rejected against a 30 ms baseline");
        const double nan_delay[] = {std::nan("")};
        check(!ntp_delay_passes_filter(nan_delay, 1) &&
              !ntp_delay_passes_filter(nullptr, 5) &&
              !ntp_delay_passes_filter(normal, 0),
              "invalid delay-gate input is rejected");
    }

    {
        // Comparison-reference gate: the strict primary gate rejects a 200 ms
        // warm-up reply, but the lenient reference gate accepts it against the
        // reference's own 60 ms baseline so Internet servers join promptly.
        const double internet_warmup[] = {58.0, 60.0, 62.0, 200.0};
        check(!ntp_delay_passes_filter(internet_warmup, 4) &&
              ntp_reference_delay_passes_filter(internet_warmup, 4),
              "a 200 ms warm-up reply passes the reference gate but not the primary gate");
        const double internet_spike[] = {58.0, 60.0, 62.0, 300.0};
        check(!ntp_reference_delay_passes_filter(internet_spike, 4),
              "a 300 ms warm-up spike is still rejected against a 60 ms baseline");
        const double internet_single[] = {60.0};
        check(ntp_reference_delay_passes_filter(internet_single, 1),
              "a lone Internet reply passes against its own baseline");
        const double internet_settled_bad[] = {58.0, 60.0, 62.0, 61.0, 59.0, 300.0};
        const double internet_settled_ok[] = {58.0, 60.0, 62.0, 61.0, 59.0, 200.0};
        check(ntp_reference_delay_passes_filter(internet_settled_ok, 6) &&
              !ntp_reference_delay_passes_filter(internet_settled_bad, 6),
              "the adaptive gate takes over after warm-up");
        const double nan_ref[] = {std::nan("")};
        check(!ntp_reference_delay_passes_filter(nan_ref, 1) &&
              !ntp_reference_delay_passes_filter(nullptr, 5) &&
              !ntp_reference_delay_passes_filter(internet_single, 0),
              "invalid reference-gate input is rejected");
    }

    {
        const double normal[] = {0.10, 0.20, -0.10, 0.30, -0.20};
        check(ntp_offset_passes_filter(normal, 5),
              "normal NTP offset variation passes the offset gate");
        const double one_second_glitch[] = {0.10, 0.20, -0.10, 0.30, -1000.0};
        check(!ntp_offset_passes_filter(one_second_glitch, 5),
              "a single -1000 ms clock-step outlier is rejected");
        const double positive_glitch[] = {0.10, 0.20, -0.10, 0.30, 1000.0};
        check(!ntp_offset_passes_filter(positive_glitch, 5),
              "a single +1000 ms clock-step outlier is rejected");
        const double early_glitch[] = {0.20, -1000.0};
        check(!ntp_offset_passes_filter(early_glitch, 2),
              "an early one-second offset jump is rejected against the first sample");
        const double sustained_step[] = {0.10, 0.20, -1000.0, -1000.0, -1000.0};
        check(ntp_offset_passes_filter(sustained_step, 5),
              "a sustained clock step passes once it dominates the offset window");
        const double small_step[] = {0.10, 0.20, -0.10, 0.30, 25.0};
        check(ntp_offset_passes_filter(small_step, 5),
              "a 25 ms phase step passes the offset gate");
        const double noisy_glitch[] = {45.0, 60.0, 40.0, 55.0, 50.0, 1000.0};
        check(!ntp_offset_passes_filter(noisy_glitch, 6),
              "the offset gate adapts to a noisy baseline and still rejects 1000 ms");
        const double nan_offset[] = {std::nan("")};
        check(!ntp_offset_passes_filter(nan_offset, 1) &&
              !ntp_offset_passes_filter(nullptr, 5) &&
              !ntp_offset_passes_filter(normal, 0),
              "invalid offset-gate input is rejected");
    }

    {
        NtpDelayFilterSettings early;
        early.window_samples = 5;
        early.warmup_samples = 2;
        early.early_limit_ms = 1.0;
        early.minimum_limit_ms = 50.0;
        early.median_multiplier = 100.0;
        const double early_ok[] = {0.5, 0.8};
        const double early_bad[] = {0.5, 2.0};
        check(ntp_delay_passes_filter(early_ok, 2, early),
              "custom delay warm-up limit accepts a reply below it");
        check(!ntp_delay_passes_filter(early_bad, 2, early),
              "custom delay warm-up limit rejects a reply above it");
        NtpDelayFilterSettings adaptive;
        adaptive.window_samples = 3;
        adaptive.warmup_samples = 1;
        adaptive.early_limit_ms = 0.0;
        adaptive.minimum_limit_ms = 4.0;
        adaptive.median_multiplier = 2.0;
        const double adaptive_ok[] = {1.0, 3.0, 5.0};
        const double adaptive_bad[] = {1.0, 3.0, 7.0};
        check(ntp_delay_passes_filter(adaptive_ok, 3, adaptive),
              "custom delay window, minimum, and median multiplier accept 5 ms");
        check(!ntp_delay_passes_filter(adaptive_bad, 3, adaptive),
              "custom delay gate rejects 7 ms against a 6 ms calculated limit");
        adaptive.warmup_samples = 3;
        check(!ntp_delay_passes_filter(adaptive_ok, 3, adaptive),
              "invalid delay warm-up equal to the window is rejected");
    }

    {
        NtpOffsetFilterSettings early;
        early.window_samples = 4;
        early.warmup_samples = 2;
        early.early_limit_ms = 10.0;
        early.minimum_limit_ms = 20.0;
        early.mad_multiplier = 3.0;
        const double early_ok[] = {0.0, 20.0, 15.0};
        const double early_bad[] = {0.0, 20.0, 40.0};
        check(ntp_offset_passes_filter(early_ok, 3, early),
              "custom offset warm-up comparison accepts a 5 ms change");
        check(!ntp_offset_passes_filter(early_bad, 3, early),
              "custom offset warm-up comparison rejects a 20 ms change above its 10 ms limit");
        const double adaptive_ok[] = {0.0, 1.0, 2.0, 22.0};
        const double adaptive_bad[] = {0.0, 1.0, 2.0, 25.0};
        check(ntp_offset_passes_filter(adaptive_ok, 4, early),
              "custom offset MAD limit accepts a 20 ms deviation");
        check(!ntp_offset_passes_filter(adaptive_bad, 4, early),
              "custom offset MAD limit rejects a 23 ms deviation");
    }

    {
        NtpFilterSettings settings;
        check(ntp_filter_settings_valid(settings), "default NTP filter settings are valid");
        settings.history_samples = 500;
        settings.jitter_window_samples = 250;
        settings.delta_average_trim_count = 2;
        settings.delta_average_trim_min_samples = 5;
        settings.display_delay.window_samples = 10;
        settings.display_delay.warmup_samples = 3;
        settings.display_delay.early_limit_ms = 20.0;
        settings.display_delay.minimum_limit_ms = 7.5;
        settings.display_delay.median_multiplier = 5.0;
        settings.offset.window_samples = 9;
        settings.offset.warmup_samples = 2;
        settings.offset.early_limit_ms = 250.0;
        settings.offset.minimum_limit_ms = 150.0;
        settings.offset.mad_multiplier = 6.0;
        settings.sync_delay.window_samples = 20;
        settings.sync_delay.warmup_samples = 5;
        settings.sync_delay.early_limit_ms = 15.0;
        settings.sync_delay.minimum_limit_ms = 8.0;
        settings.sync_delay.median_multiplier = 3.5;
        settings.sync_min_interval_ms = 2500;
        settings.query_timeout_ms = 5000;
        check(ntp_filter_settings_valid(settings),
              "fully customized NTP filter settings are valid");
        settings.delta_average_trim_min_samples = 4;
        check(!ntp_filter_settings_valid(settings),
              "trim start below 2 x trim + 1 is rejected");
        settings.delta_average_trim_min_samples = 5;
        settings.offset.mad_multiplier = 0.0;
        check(!ntp_filter_settings_valid(settings),
              "zero offset MAD multiplier is rejected");
        settings.offset.mad_multiplier = 6.0;
        settings.sync_min_interval_ms = 50;
        check(!ntp_filter_settings_valid(settings),
              "sync interval below its 100 ms minimum is rejected");
        settings.sync_min_interval_ms = 2500;
        settings.display_delay.warmup_samples = 10;
        check(!ntp_filter_settings_valid(settings),
              "delay warm-up equal to the window is rejected");
    }

    {
        NtpServerList list{};
        check(list.count == 0, "new server list starts empty");
        check(ntp_server_list_add(list, L"  time.cloudflare.com\t") &&
              list.count == 1 && std::wcscmp(list.servers[0], L"time.cloudflare.com") == 0,
              "server list trims surrounding whitespace");
        check(!ntp_server_list_add(list, L"TIME.CLOUDFLARE.COM") && list.count == 1,
              "server list rejects case-insensitive duplicates");
        check(!ntp_server_list_add(list, L"   ") && !ntp_server_list_add(list, nullptr) &&
              list.count == 1, "server list rejects blank and null entries");
        check(!ntp_server_list_add(list, L"bad host") && list.count == 1,
              "server list rejects embedded whitespace");
        wchar_t longName[257] = {};
        for (int i = 0; i < 256; ++i) longName[i] = L'a';
        longName[256] = L'\0';
        check(!ntp_server_list_add(list, longName) && list.count == 1,
              "server list rejects names that do not fit the 255-character field");
    }
    {
        const wchar_t* names[] = {L"one.test", L"two.test", L"three.test", L"four.test", L"five.test"};
        NtpServerList list{};
        bool added = true;
        for (const wchar_t* name : names)
            added = ntp_server_list_add(list, name) && added;
        check(added && list.count == NTP_MAX_SERVERS, "server list accepts five references");
        check(!ntp_server_list_add(list, L"six.test") && list.count == NTP_MAX_SERVERS,
              "server list refuses a sixth reference");
        NtpServerList same = list;
        same.servers[2][0] = L'T';
        check(ntp_server_list_equal(list, same),
              "server list equality ignores hostname case");
        same.interval_ms[0] = 1000;
        check(!ntp_server_list_equal(list, same),
              "server list equality includes per-server intervals");
        same.interval_ms[0] = 0;
        same.count = 4;
        check(!ntp_server_list_equal(list, same), "server list equality compares reference count");
    }

    {
        const bool elevated = ntp_is_elevated();
        NtpSystemTimePrivilege privilege;
        DWORD error = 0;
        const bool enabled = privilege.enable(&error);
        if (elevated)
            check(enabled, "elevated process can enable SE_SYSTEMTIME_NAME");
        else
            check(!enabled && error == ERROR_PRIVILEGE_NOT_HELD,
                  "non-elevated process reports ERROR_PRIVILEGE_NOT_HELD");
        privilege.restore();
    }

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
