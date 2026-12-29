#pragma once

// Lean NTPv4 client core for Windows.
// Protocol math follows the original NTP-Client by Jakub Parez (WTFPL);
// packet validation, arithmetic, and clock handling were rewritten here.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cwchar>

#include "ntp_consensus.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <windows.h>

constexpr unsigned NTP_DEFAULT_TIMEOUT_MS = 3000;
constexpr unsigned NTP_JITTER_WINDOW = 100;
constexpr unsigned NTP_JITTER_WINDOW_MAX = 2000;
constexpr int NTP_DELAY_FILTER_WINDOW = 15;
constexpr int NTP_DELAY_FILTER_WINDOW_MAX = 64;
constexpr int NTP_OFFSET_FILTER_WINDOW = 5;
constexpr int NTP_OFFSET_FILTER_WINDOW_MAX = 64;
constexpr int NTP_HISTORY_MIN = 20;
constexpr int NTP_HISTORY_MAX = 2000;
constexpr int NTP_TRIM_MAX = 20;
constexpr int NTP_SYNC_INTERVAL_MIN_MS = 100;
constexpr int NTP_SYNC_INTERVAL_MAX_MS = 60000;
constexpr int NTP_QUERY_TIMEOUT_MIN_MS = 200;
constexpr int NTP_QUERY_TIMEOUT_MAX_MS = 60000;
constexpr double NTP_FILTER_LIMIT_MAX_MS = 100000.0;
constexpr double NTP_FILTER_MULTIPLIER_MIN = 0.001;
constexpr double NTP_FILTER_MULTIPLIER_MAX = 1000.0;
constexpr int NTP_MAX_SERVERS = 5;
constexpr size_t NTP_SERVER_NAME_CHARS = 256;

// Runtime knobs for the NTP outlier gates, averages, and clock-sync loop.
// The defaults preserve the original built-in behaviour; the GUI overrides
// them from [NtpFilters] in the settings file.
struct NtpDelayFilterSettings
{
    int window_samples = NTP_DELAY_FILTER_WINDOW;
    int warmup_samples = 4;          // samples using the fixed early limit
    double early_limit_ms = 10.0;
    double minimum_limit_ms = 5.0;
    double median_multiplier = 4.0;
};

struct NtpOffsetFilterSettings
{
    int window_samples = NTP_OFFSET_FILTER_WINDOW;
    int warmup_samples = 1;          // samples accepted before pair comparison
    double early_limit_ms = 100.0;
    double minimum_limit_ms = 100.0;
    double mad_multiplier = 8.0;
};

struct NtpFilterSettings
{
    int history_samples = 200;
    int jitter_window_samples = NTP_JITTER_WINDOW;
    int delta_average_trim_count = 1;
    int delta_average_trim_min_samples = 5;
    NtpDelayFilterSettings display_delay{};
    NtpOffsetFilterSettings offset{};
    NtpDelayFilterSettings sync_delay{15, 4, 10.0, 4.0, 3.0};
    int sync_min_interval_ms = 1000;
    int query_timeout_ms = NTP_DEFAULT_TIMEOUT_MS;
    NtpConsensusSettings consensus{};
};

// Ordered reference list. Entry 0 is the primary (clock-sync) server; the
// remaining entries are comparison references only.
struct NtpServerList
{
    wchar_t servers[NTP_MAX_SERVERS][NTP_SERVER_NAME_CHARS] = {};
    unsigned interval_ms[NTP_MAX_SERVERS] = {};
    int count = 0;
};

enum class NtpQueryStatus
{
    Ok = 0,
    InvalidArgument,
    WinsockInit,
    ResolveFailed,
    SocketFailed,
    SendFailed,
    Timeout,
    ReceiveFailed,
    BadResponse,
    KissOfDeath,
    Unsynchronized,
    Cancelled,
};

struct NtpSample
{
    double offset_ms = 0.0;          // true NTP offset: add this to the local clock
    double delay_ms = 0.0;           // network round-trip delay, server processing removed
    double jitter_ms = 0.0;          // mean |delay[n] - delay[n-1]| over the configured jitter window
    double delta_ms = 0.0;           // legacy display value: offset_ms + delay_ms
    double rtt_ms = 0.0;             // raw client round-trip time
    uint64_t server_time_filetime = 0; // estimated UTC at response arrival (FILETIME ticks)
    unsigned stratum = 0;
};

struct NtpQueryResult
{
    NtpQueryStatus status = NtpQueryStatus::Ok;
    DWORD win_error = 0;
    wchar_t detail[160] = {};
    NtpSample sample;
};

// Short status suitable for a compact UI label.
const wchar_t* ntp_status_text(NtpQueryStatus status) noexcept;

// Appends one server name after trimming edge whitespace. Rejects empty,
// overlong, embedded-whitespace, duplicate (case-insensitive) and surplus
// entries. The list remains unchanged on failure.
bool ntp_server_list_add(NtpServerList& list, const wchar_t* server) noexcept;
bool ntp_server_list_equal(const NtpServerList& a, const NtpServerList& b) noexcept;

// Pure NTP metric calculation. Timestamps use the 64-bit NTP 32.32 format.
// elapsed_ms is the monotonic client round-trip time from just before send
// to just after receive. Returns false for impossible timestamps/ranges.
bool ntp_compute_metrics(uint64_t t1, uint64_t t2, uint64_t t3, uint64_t t4,
                         double elapsed_ms, double* offset_ms, double* delay_ms) noexcept;

// Rejects an NTP reply whose round-trip delay is implausibly far above the
// recent baseline. recent_delays is oldest..newest and includes the candidate
// as its last element. The first warmup_samples use early_limit_ms; after that
// the gate is max(minimum_limit_ms, median_multiplier x the median delay).
bool ntp_delay_passes_filter(const double* recent_delays, int count,
                             const NtpDelayFilterSettings& settings = NtpDelayFilterSettings{}) noexcept;

// Same role as ntp_delay_passes_filter but for comparison references: the first
// warmup_samples replies are accepted against max(early_limit_ms,
// median_multiplier x the median so far) so an Internet reference with a
// legitimate 20-200 ms baseline is not rejected merely because the gate is
// tuned for a LAN. Afterwards ntp_delay_passes_filter applies unchanged.
bool ntp_reference_delay_passes_filter(const double* recent_delays, int count,
                                       const NtpDelayFilterSettings& settings = NtpDelayFilterSettings{}) noexcept;

// Rejects a one-off clock-offset discontinuity, such as a server timestamp
// glitch of one second, against the median of the recent delay-clean offsets.
// recent_offsets is oldest..newest and includes the candidate as its last
// element. A sustained step is accepted once it becomes the window majority.
bool ntp_offset_passes_filter(const double* recent_offsets, int count,
                              const NtpOffsetFilterSettings& settings = NtpOffsetFilterSettings{}) noexcept;

// Range and relationship validation for settings loaded from disk or entered
// in the NTP Filters dialog.
bool ntp_filter_settings_valid(const NtpFilterSettings& settings) noexcept;
bool ntp_filter_settings_equal(const NtpFilterSettings& a, const NtpFilterSettings& b) noexcept;

// Current UTC as a Windows FILETIME (100 ns ticks since 1601).
uint64_t ntp_now_utc_filetime() noexcept;

class NtpClient
{
public:
    NtpClient() noexcept;
    ~NtpClient();
    NtpClient(const NtpClient&) = delete;
    NtpClient& operator=(const NtpClient&) = delete;

    // Clears jitter history, for example when a new monitoring run begins.
    void reset() noexcept;
    // Selects how many accepted delay differences feed the streaming jitter.
    void set_jitter_window(int samples) noexcept;

    // Query an IPv4/IPv6 address or hostname on UDP port 123.
    // If cancel_generation is non-null, the query is abandoned once the atomic
    // value differs from expected_generation (checked at least every ~50 ms).
    NtpQueryResult query(const wchar_t* server, unsigned timeout_ms,
                         const std::atomic<uint64_t>* cancel_generation = nullptr,
                         uint64_t expected_generation = 0) noexcept;

private:
    bool winsock_ready_ = false;
    bool have_previous_delay_ = false;
    double previous_delay_ms_ = 0.0;
    double jitter_ms_ = 0.0;
    double jitter_diffs_[NTP_JITTER_WINDOW_MAX] = {};
    int jitter_window_ = static_cast<int>(NTP_JITTER_WINDOW);
    int jitter_next_ = 0;
    int jitter_count_ = 0;
    long long qpc_frequency_ = 0;
};

// Apply a just-measured offset to the Windows UTC clock. Requires administrator
// rights (SE_SYSTEMTIME_NAME). On failure, win_error receives GetLastError().
bool ntp_set_system_clock(double offset_ms, DWORD* win_error = nullptr) noexcept;

// Enables SE_SYSTEMTIME_NAME on the current process token for the lifetime of
// the guard and restores the previous token state afterwards. Elevation alone
// does not guarantee that this privilege is enabled (SetSystemTimeAdjustmentPrecise
// explicitly requires it to be enabled with AdjustTokenPrivileges).
class NtpSystemTimePrivilege
{
public:
    NtpSystemTimePrivilege() noexcept = default;
    ~NtpSystemTimePrivilege();
    NtpSystemTimePrivilege(const NtpSystemTimePrivilege&) = delete;
    NtpSystemTimePrivilege& operator=(const NtpSystemTimePrivilege&) = delete;

    bool enable(DWORD* win_error = nullptr) noexcept;
    void restore() noexcept;

private:
    HANDLE token_ = nullptr;
    TOKEN_PRIVILEGES previous_{};
    DWORD previous_size_ = 0;
    bool changed_ = false;
};

// True when the current process token is elevated.
bool ntp_is_elevated() noexcept;
