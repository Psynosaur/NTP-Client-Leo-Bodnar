#include "ntp_core.h"

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ws2tcpip.h>

namespace
{
constexpr uint64_t kFiletimeUnixEpoch = 116444736000000000ULL;
constexpr uint64_t kNtpUnixEpochSeconds = 2208988800ULL;
constexpr double kFpToMs = 1000.0 / 4294967296.0;

uint64_t read_be64(const unsigned char* p) noexcept
{
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i)
        value = (value << 8) | p[i];
    return value;
}

void write_be64(unsigned char* p, uint64_t value) noexcept
{
    for (int i = 7; i >= 0; --i)
    {
        p[i] = static_cast<unsigned char>(value & 0xffU);
        value >>= 8;
    }
}

uint64_t now_utc_filetime() noexcept
{
    using GetPreciseFn = void (WINAPI*)(LPFILETIME);
    static const GetPreciseFn precise_fn = []() -> GetPreciseFn
    {
        HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
        if (kernel == nullptr)
            return nullptr;
        return reinterpret_cast<GetPreciseFn>(
            reinterpret_cast<void*>(GetProcAddress(kernel, "GetSystemTimePreciseAsFileTime")));
    }();

    FILETIME ft{};
    if (precise_fn != nullptr)
        precise_fn(&ft);
    else
        GetSystemTimeAsFileTime(&ft);
    return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

uint64_t filetime_to_ntp(uint64_t filetime) noexcept
{
    if (filetime <= kFiletimeUnixEpoch)
        return 0;
    const uint64_t unix_ticks = filetime - kFiletimeUnixEpoch;
    const uint64_t seconds = unix_ticks / 10000000ULL + kNtpUnixEpochSeconds;
    const uint32_t fraction = static_cast<uint32_t>(
        ((unix_ticks % 10000000ULL) << 32) / 10000000ULL);
    return (static_cast<uint64_t>(static_cast<uint32_t>(seconds)) << 32) | fraction;
}

int64_t signed_ntp_difference(uint64_t a, uint64_t b) noexcept
{
    const uint64_t bits = a - b;
    int64_t value = 0;
    static_assert(sizeof(value) == sizeof(bits), "unexpected integer width");
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

void set_detail(NtpQueryResult& out, const wchar_t* format, ...) noexcept
{
    va_list args;
    va_start(args, format);
    _vsnwprintf(out.detail, sizeof(out.detail) / sizeof(out.detail[0]), format, args);
    va_end(args);
    out.detail[sizeof(out.detail) / sizeof(out.detail[0]) - 1] = L'\0';
}

struct AddrInfoGuard
{
    ADDRINFOW* value = nullptr;
    ~AddrInfoGuard()
    {
        if (value != nullptr)
            FreeAddrInfoW(value);
    }
};

struct SocketGuard
{
    SOCKET value = INVALID_SOCKET;
    ~SocketGuard()
    {
        if (value != INVALID_SOCKET)
            closesocket(value);
    }
};

bool is_cancelled(const std::atomic<uint64_t>* cancel_generation, uint64_t expected) noexcept
{
    return cancel_generation != nullptr &&
           cancel_generation->load(std::memory_order_relaxed) != expected;
}

} // namespace

uint64_t ntp_now_utc_filetime() noexcept
{
    return now_utc_filetime();
}

const wchar_t* ntp_status_text(NtpQueryStatus status) noexcept
{
    switch (status)
    {
    case NtpQueryStatus::Ok:                 return L"OK";
    case NtpQueryStatus::InvalidArgument:    return L"Invalid server";
    case NtpQueryStatus::WinsockInit:        return L"Winsock init failed";
    case NtpQueryStatus::ResolveFailed:      return L"Server not found";
    case NtpQueryStatus::SocketFailed:       return L"Socket error";
    case NtpQueryStatus::SendFailed:         return L"Send failed";
    case NtpQueryStatus::Timeout:            return L"Timeout";
    case NtpQueryStatus::ReceiveFailed:      return L"Receive error";
    case NtpQueryStatus::BadResponse:        return L"Bad NTP reply";
    case NtpQueryStatus::KissOfDeath:        return L"Server rejected (KoD)";
    case NtpQueryStatus::Unsynchronized:     return L"Server unsynchronized";
    case NtpQueryStatus::Cancelled:          return L"Cancelled";
    }
    return L"Unknown error";
}

bool ntp_server_list_add(NtpServerList& list, const wchar_t* server) noexcept
{
    if (server == nullptr || list.count < 0 || list.count >= NTP_MAX_SERVERS)
        return false;
    const wchar_t* begin = server;
    while (*begin == L' ' || *begin == L'\t' || *begin == L'\r' || *begin == L'\n')
        ++begin;
    const wchar_t* end = begin + std::wcslen(begin);
    while (end > begin && (end[-1] == L' ' || end[-1] == L'\t' || end[-1] == L'\r' || end[-1] == L'\n'))
        --end;
    const size_t length = static_cast<size_t>(end - begin);
    if (length == 0 || length >= NTP_SERVER_NAME_CHARS)
        return false;
    for (const wchar_t* p = begin; p < end; ++p)
    {
        if (*p == L' ' || *p == L'\t' || *p == L'\r' || *p == L'\n')
            return false;
    }

    wchar_t name[NTP_SERVER_NAME_CHARS] = {};
    std::wmemcpy(name, begin, length);
    for (int i = 0; i < list.count; ++i)
    {
        if (_wcsicmp(list.servers[i], name) == 0)
            return false;
    }
    std::wmemcpy(list.servers[list.count], name, length + 1);
    list.interval_ms[list.count] = 0;
    ++list.count;
    return true;
}

bool ntp_server_list_equal(const NtpServerList& a, const NtpServerList& b) noexcept
{
    if (a.count != b.count)
        return false;
    for (int i = 0; i < a.count; ++i)
    {
        if (_wcsicmp(a.servers[i], b.servers[i]) != 0 ||
            a.interval_ms[i] != b.interval_ms[i])
            return false;
    }
    return true;
}

bool ntp_compute_metrics(uint64_t t1, uint64_t t2, uint64_t t3, uint64_t t4,
                         double elapsed_ms, double* offset_ms, double* delay_ms) noexcept
{
    if (offset_ms == nullptr || delay_ms == nullptr || !(elapsed_ms >= 0.0) ||
        !std::isfinite(elapsed_ms))
        return false;

    const int64_t server_processing_fp = signed_ntp_difference(t3, t2);
    if (server_processing_fp < 0)
        return false;

    const double d1 = static_cast<double>(signed_ntp_difference(t2, t1));
    const double d2 = static_cast<double>(signed_ntp_difference(t3, t4));
    const double offset = (d1 + d2) * 0.5 * kFpToMs;
    const double processing_ms = static_cast<double>(server_processing_fp) * kFpToMs;
    double delay = elapsed_ms - processing_ms;

    // A tiny negative result can come from timestamp quantization; a large one
    // means the reply timestamps are not consistent with the client's clock.
    if (delay < -0.25)
        return false;
    if (delay < 0.0)
        delay = 0.0;
    if (!std::isfinite(offset) || !std::isfinite(delay))
        return false;

    *offset_ms = offset;
    *delay_ms = delay;
    return true;
}

namespace
{
bool delay_filter_settings_valid(const NtpDelayFilterSettings& settings) noexcept
{
    return settings.window_samples >= 2 &&
           settings.window_samples <= NTP_DELAY_FILTER_WINDOW_MAX &&
           settings.warmup_samples >= 0 &&
           settings.warmup_samples < settings.window_samples &&
           std::isfinite(settings.early_limit_ms) && settings.early_limit_ms >= 0.0 &&
           settings.early_limit_ms <= NTP_FILTER_LIMIT_MAX_MS &&
           std::isfinite(settings.minimum_limit_ms) && settings.minimum_limit_ms >= 0.0 &&
           settings.minimum_limit_ms <= NTP_FILTER_LIMIT_MAX_MS &&
           std::isfinite(settings.median_multiplier) &&
           settings.median_multiplier >= NTP_FILTER_MULTIPLIER_MIN &&
           settings.median_multiplier <= NTP_FILTER_MULTIPLIER_MAX;
}

bool offset_filter_settings_valid(const NtpOffsetFilterSettings& settings) noexcept
{
    return settings.window_samples >= 2 &&
           settings.window_samples <= NTP_OFFSET_FILTER_WINDOW_MAX &&
           settings.warmup_samples >= 1 &&
           settings.warmup_samples < settings.window_samples &&
           std::isfinite(settings.early_limit_ms) && settings.early_limit_ms >= 0.0 &&
           settings.early_limit_ms <= NTP_FILTER_LIMIT_MAX_MS &&
           std::isfinite(settings.minimum_limit_ms) && settings.minimum_limit_ms >= 0.0 &&
           settings.minimum_limit_ms <= NTP_FILTER_LIMIT_MAX_MS &&
           std::isfinite(settings.mad_multiplier) &&
           settings.mad_multiplier >= NTP_FILTER_MULTIPLIER_MIN &&
           settings.mad_multiplier <= NTP_FILTER_MULTIPLIER_MAX;
}
} // namespace

bool ntp_delay_passes_filter(const double* recent_delays, int count,
                             const NtpDelayFilterSettings& settings) noexcept
{
    if (recent_delays == nullptr || count <= 0 || !delay_filter_settings_valid(settings))
        return false;
    if (count > settings.window_samples)
    {
        recent_delays += count - settings.window_samples;
        count = settings.window_samples;
    }
    double sorted[NTP_DELAY_FILTER_WINDOW_MAX] = {};
    for (int i = 0; i < count; ++i)
    {
        if (!std::isfinite(recent_delays[i]))
            return false;
        sorted[i] = recent_delays[i];
    }
    if (count <= settings.warmup_samples)
        return recent_delays[count - 1] <= settings.early_limit_ms;
    std::sort(sorted, sorted + count);
    const double median_delay = sorted[count / 2];
    const double delay_limit = std::max(settings.minimum_limit_ms,
                                        settings.median_multiplier * median_delay);
    return recent_delays[count - 1] <= delay_limit;
}

bool ntp_reference_delay_passes_filter(const double* recent_delays, int count,
                                       const NtpDelayFilterSettings& settings) noexcept
{
    if (recent_delays == nullptr || count <= 0 || count > NTP_DELAY_FILTER_WINDOW_MAX ||
        !delay_filter_settings_valid(settings))
        return false;
    for (int i = 0; i < count; ++i)
    {
        if (!std::isfinite(recent_delays[i]))
            return false;
    }
    if (count <= settings.warmup_samples)
    {
        // Lenient warm-up: accept against the baseline built so far so an
        // Internet reference with a legitimate 20-200 ms delay is not rejected
        // while its first few replies arrive.
        double sorted[NTP_DELAY_FILTER_WINDOW_MAX] = {};
        std::memcpy(sorted, recent_delays, static_cast<size_t>(count) * sizeof(double));
        std::sort(sorted, sorted + count);
        const double limit = std::max(settings.early_limit_ms,
                                      settings.median_multiplier * sorted[(count - 1) / 2]);
        return recent_delays[count - 1] <= limit;
    }
    return ntp_delay_passes_filter(recent_delays, count, settings);
}

bool ntp_offset_passes_filter(const double* recent_offsets, int count,
                              const NtpOffsetFilterSettings& settings) noexcept
{
    if (recent_offsets == nullptr || count <= 0 || !offset_filter_settings_valid(settings))
        return false;
    if (count > settings.window_samples)
    {
        recent_offsets += count - settings.window_samples;
        count = settings.window_samples;
    }
    double sorted[NTP_OFFSET_FILTER_WINDOW_MAX] = {};
    for (int i = 0; i < count; ++i)
    {
        if (!std::isfinite(recent_offsets[i]))
            return false;
        sorted[i] = recent_offsets[i];
    }
    if (count == 1)
        return true;
    if (count <= settings.warmup_samples + 1)
        return std::fabs(recent_offsets[count - 1] - recent_offsets[count - 2]) <=
               settings.early_limit_ms;
    std::sort(sorted, sorted + count);
    const double median = sorted[count / 2];
    double deviations[NTP_OFFSET_FILTER_WINDOW_MAX] = {};
    for (int i = 0; i < count; ++i)
        deviations[i] = std::fabs(recent_offsets[i] - median);
    std::sort(deviations, deviations + count);
    const double mad = deviations[count / 2];
    const double limit = std::max(settings.minimum_limit_ms, settings.mad_multiplier * mad);
    return std::fabs(recent_offsets[count - 1] - median) <= limit;
}

bool ntp_filter_settings_valid(const NtpFilterSettings& settings) noexcept
{
    if (settings.history_samples < NTP_HISTORY_MIN ||
        settings.history_samples > NTP_HISTORY_MAX ||
        settings.jitter_window_samples < 2 ||
        settings.jitter_window_samples > static_cast<int>(NTP_JITTER_WINDOW_MAX) ||
        settings.delta_average_trim_count < 0 ||
        settings.delta_average_trim_count > NTP_TRIM_MAX ||
        settings.delta_average_trim_min_samples < 1 ||
        settings.delta_average_trim_min_samples > settings.history_samples ||
        (settings.delta_average_trim_count > 0 &&
         settings.delta_average_trim_min_samples < 2 * settings.delta_average_trim_count + 1) ||
        !delay_filter_settings_valid(settings.display_delay) ||
        !offset_filter_settings_valid(settings.offset) ||
        !delay_filter_settings_valid(settings.sync_delay) ||
        settings.sync_min_interval_ms < NTP_SYNC_INTERVAL_MIN_MS ||
        settings.sync_min_interval_ms > NTP_SYNC_INTERVAL_MAX_MS ||
        settings.query_timeout_ms < NTP_QUERY_TIMEOUT_MIN_MS ||
        settings.query_timeout_ms > NTP_QUERY_TIMEOUT_MAX_MS ||
        settings.consensus.min_sources < 2 ||
        settings.consensus.min_sources > NTP_CONSENSUS_MAX_SOURCES ||
        !std::isfinite(settings.consensus.stratum_allowance_ms) ||
        settings.consensus.stratum_allowance_ms < 0.0 ||
        settings.consensus.stratum_allowance_ms > 1000.0 ||
        !std::isfinite(settings.consensus.min_lambda_ms) ||
        settings.consensus.min_lambda_ms < 0.0 ||
        settings.consensus.min_lambda_ms > 100.0 ||
        !std::isfinite(settings.consensus.max_lambda_ms) ||
        settings.consensus.max_lambda_ms < settings.consensus.min_lambda_ms ||
        settings.consensus.max_lambda_ms > 100000.0)
        return false;
    return true;
}

bool ntp_filter_settings_equal(const NtpFilterSettings& a, const NtpFilterSettings& b) noexcept
{
    return a.history_samples == b.history_samples &&
           a.jitter_window_samples == b.jitter_window_samples &&
           a.delta_average_trim_count == b.delta_average_trim_count &&
           a.delta_average_trim_min_samples == b.delta_average_trim_min_samples &&
           a.display_delay.window_samples == b.display_delay.window_samples &&
           a.display_delay.warmup_samples == b.display_delay.warmup_samples &&
           a.display_delay.early_limit_ms == b.display_delay.early_limit_ms &&
           a.display_delay.minimum_limit_ms == b.display_delay.minimum_limit_ms &&
           a.display_delay.median_multiplier == b.display_delay.median_multiplier &&
           a.offset.window_samples == b.offset.window_samples &&
           a.offset.warmup_samples == b.offset.warmup_samples &&
           a.offset.early_limit_ms == b.offset.early_limit_ms &&
           a.offset.minimum_limit_ms == b.offset.minimum_limit_ms &&
           a.offset.mad_multiplier == b.offset.mad_multiplier &&
           a.sync_delay.window_samples == b.sync_delay.window_samples &&
           a.sync_delay.warmup_samples == b.sync_delay.warmup_samples &&
           a.sync_delay.early_limit_ms == b.sync_delay.early_limit_ms &&
           a.sync_delay.minimum_limit_ms == b.sync_delay.minimum_limit_ms &&
           a.sync_delay.median_multiplier == b.sync_delay.median_multiplier &&
           a.sync_min_interval_ms == b.sync_min_interval_ms &&
           a.query_timeout_ms == b.query_timeout_ms &&
           a.consensus.min_sources == b.consensus.min_sources &&
           a.consensus.stratum_allowance_ms == b.consensus.stratum_allowance_ms &&
           a.consensus.min_lambda_ms == b.consensus.min_lambda_ms &&
           a.consensus.max_lambda_ms == b.consensus.max_lambda_ms;
}

NtpClient::NtpClient() noexcept
{
    WSADATA wsa{};
    winsock_ready_ = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
    LARGE_INTEGER frequency{};
    if (QueryPerformanceFrequency(&frequency) && frequency.QuadPart > 0)
        qpc_frequency_ = frequency.QuadPart;
    reset();
}

NtpClient::~NtpClient()
{
    if (winsock_ready_)
        WSACleanup();
}

void NtpClient::reset() noexcept
{
    have_previous_delay_ = false;
    previous_delay_ms_ = 0.0;
    jitter_ms_ = 0.0;
    std::memset(jitter_diffs_, 0, sizeof(jitter_diffs_));
    jitter_next_ = 0;
    jitter_count_ = 0;
}

void NtpClient::set_jitter_window(int samples) noexcept
{
    const int window = std::clamp(samples, 2, static_cast<int>(NTP_JITTER_WINDOW_MAX));
    if (window == jitter_window_)
        return;
    jitter_window_ = window;
    have_previous_delay_ = false;
    previous_delay_ms_ = 0.0;
    jitter_ms_ = 0.0;
    std::memset(jitter_diffs_, 0, sizeof(jitter_diffs_));
    jitter_next_ = 0;
    jitter_count_ = 0;
}

NtpQueryResult NtpClient::query(const wchar_t* server, unsigned timeout_ms,
                                const std::atomic<uint64_t>* cancel_generation,
                                uint64_t expected_generation) noexcept
{
    NtpQueryResult out;
    if (server == nullptr || server[0] == L'\0' || timeout_ms == 0)
    {
        out.status = NtpQueryStatus::InvalidArgument;
        set_detail(out, L"Server name and a non-zero timeout are required.");
        return out;
    }
    if (!winsock_ready_ || qpc_frequency_ <= 0)
    {
        out.status = NtpQueryStatus::WinsockInit;
        out.win_error = static_cast<DWORD>(WSAGetLastError());
        set_detail(out, L"Winsock could not be initialized (error %lu).", out.win_error);
        return out;
    }

    ADDRINFOW hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    AddrInfoGuard addresses;
    const int gai = GetAddrInfoW(server, L"123", &hints, &addresses.value);
    if (gai != 0 || addresses.value == nullptr)
    {
        out.status = NtpQueryStatus::ResolveFailed;
        out.win_error = static_cast<DWORD>(gai);
        set_detail(out, L"Could not resolve '%ls' (error %d).", server, gai);
        return out;
    }

    NtpQueryResult last_error;
    last_error.status = NtpQueryStatus::Timeout;
    set_detail(last_error, L"No reply within %u ms.", timeout_ms);
    const ULONGLONG deadline = GetTickCount64() + timeout_ms;
    int addresses_left = 0;
    for (const ADDRINFOW* remaining_address = addresses.value; remaining_address != nullptr;
         remaining_address = remaining_address->ai_next)
        ++addresses_left;

    for (ADDRINFOW* ai = addresses.value; ai != nullptr; ai = ai->ai_next)
    {
        if (is_cancelled(cancel_generation, expected_generation))
        {
            out.status = NtpQueryStatus::Cancelled;
            set_detail(out, L"Query cancelled.");
            return out;
        }
        const ULONGLONG attempt_start = GetTickCount64();
        if (attempt_start >= deadline)
        {
            last_error.status = NtpQueryStatus::Timeout;
            last_error.win_error = 0;
            set_detail(last_error, L"No reply within %u ms.", timeout_ms);
            break;
        }
        // Share a multi-address timeout so an unreachable AAAA/IPv6 address
        // cannot consume the whole budget and hide a working IPv4 server.
        const ULONGLONG remaining_before_attempt = deadline - attempt_start;
        const int divisor = addresses_left > 0 ? addresses_left : 1;
        ULONGLONG attempt_window = remaining_before_attempt / static_cast<ULONGLONG>(divisor);
        const ULONGLONG minimum_window = remaining_before_attempt < 400 ? remaining_before_attempt : 400;
        if (attempt_window < minimum_window)
            attempt_window = minimum_window;
        if (attempt_window > remaining_before_attempt)
            attempt_window = remaining_before_attempt;
        const ULONGLONG attempt_deadline = attempt_start + attempt_window;
        if (addresses_left > 0)
            --addresses_left;

        SocketGuard sock;
        sock.value = socket(ai->ai_family, ai->ai_socktype, ai->ai_protocol);
        if (sock.value == INVALID_SOCKET)
        {
            last_error.status = NtpQueryStatus::SocketFailed;
            last_error.win_error = static_cast<DWORD>(WSAGetLastError());
            set_detail(last_error, L"socket() failed (error %lu).", last_error.win_error);
            continue;
        }
        if (connect(sock.value, ai->ai_addr, static_cast<int>(ai->ai_addrlen)) == SOCKET_ERROR)
        {
            last_error.status = NtpQueryStatus::SocketFailed;
            last_error.win_error = static_cast<DWORD>(WSAGetLastError());
            set_detail(last_error, L"UDP connect() failed (error %lu).", last_error.win_error);
            continue;
        }

        unsigned char request[48] = {};
        request[0] = 0x23; // LI=0, VN=4, client mode (3)
        request[2] = 4;    // poll
        request[3] = 0xE9; // precision -23
        const uint64_t t1 = filetime_to_ntp(now_utc_filetime());
        write_be64(request + 40, t1);

        LARGE_INTEGER qpc_start{};
        QueryPerformanceCounter(&qpc_start);
        const int sent = send(sock.value, reinterpret_cast<const char*>(request), sizeof(request), 0);
        if (sent != static_cast<int>(sizeof(request)))
        {
            last_error.status = NtpQueryStatus::SendFailed;
            last_error.win_error = static_cast<DWORD>(WSAGetLastError());
            set_detail(last_error, L"send() failed (error %lu).", last_error.win_error);
            continue;
        }

        bool ready = false;
        bool timed_out = false;
        DWORD select_error = 0;
        for (;;)
        {
            if (is_cancelled(cancel_generation, expected_generation))
            {
                out.status = NtpQueryStatus::Cancelled;
                set_detail(out, L"Query cancelled.");
                return out;
            }
            const ULONGLONG now = GetTickCount64();
            if (now >= attempt_deadline)
            {
                timed_out = true;
                break;
            }
            const ULONGLONG remaining = attempt_deadline - now;
            const DWORD slice = static_cast<DWORD>(remaining < 50 ? remaining : 50);
            fd_set read_set;
            FD_ZERO(&read_set);
            FD_SET(sock.value, &read_set);
            timeval tv{};
            tv.tv_sec = static_cast<long>(slice / 1000);
            tv.tv_usec = static_cast<long>((slice % 1000) * 1000);
            const int selected = select(0, &read_set, nullptr, nullptr, &tv);
            if (selected > 0)
            {
                ready = true;
                break;
            }
            if (selected == 0)
                continue;
            select_error = static_cast<DWORD>(WSAGetLastError());
            if (select_error == WSAEINTR)
                continue;
            break;
        }

        if (timed_out)
        {
            last_error.status = NtpQueryStatus::Timeout;
            last_error.win_error = 0;
            set_detail(last_error, L"No reply within %u ms.", timeout_ms);
            if (GetTickCount64() >= deadline)
                break;
            continue;
        }
        if (select_error != 0)
        {
            last_error.status = NtpQueryStatus::ReceiveFailed;
            last_error.win_error = select_error;
            set_detail(last_error, L"select() failed (error %lu).", select_error);
            continue;
        }
        if (!ready)
            continue;

        unsigned char response[512] = {};
        const int received = recv(sock.value, reinterpret_cast<char*>(response), sizeof(response), 0);
        if (received == SOCKET_ERROR)
        {
            const DWORD error = static_cast<DWORD>(WSAGetLastError());
            last_error.status = NtpQueryStatus::ReceiveFailed;
            last_error.win_error = error;
            if (error == WSAECONNREFUSED)
                set_detail(last_error, L"UDP port unreachable (error %lu).", error);
            else if (error == WSAETIMEDOUT)
                set_detail(last_error, L"Receive timed out (error %lu).", error);
            else
                set_detail(last_error, L"recv() failed (error %lu).", error);
            continue;
        }
        LARGE_INTEGER qpc_end{};
        QueryPerformanceCounter(&qpc_end);
        const uint64_t ft4 = now_utc_filetime();
        const double elapsed_ms =
            static_cast<double>(qpc_end.QuadPart - qpc_start.QuadPart) * 1000.0 /
            static_cast<double>(qpc_frequency_);

        if (received < 48)
        {
            last_error.status = NtpQueryStatus::BadResponse;
            last_error.win_error = 0;
            set_detail(last_error, L"Reply is shorter than the 48-byte NTP header.");
            continue;
        }
        const unsigned leap = (response[0] >> 6) & 0x03U;
        const unsigned version = (response[0] >> 3) & 0x07U;
        const unsigned mode = response[0] & 0x07U;
        if (version < 3 || version > 4 || mode != 4)
        {
            last_error.status = NtpQueryStatus::BadResponse;
            last_error.win_error = 0;
            set_detail(last_error, L"Unexpected NTP version or mode in reply.");
            continue;
        }
        if (std::memcmp(response + 24, request + 40, 8) != 0)
        {
            last_error.status = NtpQueryStatus::BadResponse;
            last_error.win_error = 0;
            set_detail(last_error, L"Reply originate timestamp does not match the request.");
            continue;
        }

        const unsigned stratum = response[1];
        if (stratum == 0)
        {
            wchar_t code[5] = {};
            for (int i = 0; i < 4; ++i)
            {
                const unsigned char ch = response[12 + i];
                code[i] = (ch >= 32 && ch < 127) ? static_cast<wchar_t>(ch) : L'?';
            }
            last_error.status = NtpQueryStatus::KissOfDeath;
            last_error.win_error = 0;
            set_detail(last_error, L"Server returned KoD %ls.", code);
            continue;
        }
        if (stratum >= 16 || leap == 3)
        {
            last_error.status = NtpQueryStatus::Unsynchronized;
            last_error.win_error = 0;
            set_detail(last_error, L"Server reports an unsynchronized clock (stratum %u).", stratum);
            continue;
        }

        const uint64_t t2 = read_be64(response + 32);
        const uint64_t t3 = read_be64(response + 40);
        const uint64_t t4 = filetime_to_ntp(ft4);
        if (t2 == 0 || t3 == 0)
        {
            last_error.status = NtpQueryStatus::BadResponse;
            last_error.win_error = 0;
            set_detail(last_error, L"Reply is missing a server timestamp.");
            continue;
        }

        double offset_ms = 0.0;
        double delay_ms = 0.0;
        if (!ntp_compute_metrics(t1, t2, t3, t4, elapsed_ms, &offset_ms, &delay_ms))
        {
            last_error.status = NtpQueryStatus::BadResponse;
            last_error.win_error = 0;
            set_detail(last_error, L"Reply timestamps are implausible.");
            continue;
        }

        if (have_previous_delay_)
        {
            jitter_diffs_[jitter_next_] = std::fabs(delay_ms - previous_delay_ms_);
            jitter_next_ = (jitter_next_ + 1) % jitter_window_;
            if (jitter_count_ < jitter_window_)
                ++jitter_count_;
            double sum = 0.0;
            for (int i = 0; i < jitter_count_; ++i)
                sum += jitter_diffs_[i];
            jitter_ms_ = jitter_count_ > 0 ? sum / static_cast<double>(jitter_count_) : 0.0;
        }
        previous_delay_ms_ = delay_ms;
        have_previous_delay_ = true;

        out.status = NtpQueryStatus::Ok;
        out.win_error = 0;
        out.detail[0] = L'\0';
        out.sample.offset_ms = offset_ms;
        out.sample.delay_ms = delay_ms;
        out.sample.jitter_ms = jitter_ms_;
        out.sample.delta_ms = offset_ms + delay_ms;
        out.sample.rtt_ms = elapsed_ms;
        out.sample.stratum = stratum;
        const long double target_ticks =
            static_cast<long double>(ft4) + static_cast<long double>(offset_ms) * 10000.0L;
        out.sample.server_time_filetime = target_ticks > 0.0L
            ? static_cast<uint64_t>(target_ticks) : 0;
        return out;
    }

    out.status = last_error.status;
    out.win_error = last_error.win_error;
    std::wmemcpy(out.detail, last_error.detail, sizeof(out.detail) / sizeof(out.detail[0]));
    return out;
}

NtpSystemTimePrivilege::~NtpSystemTimePrivilege()
{
    restore();
}

void NtpSystemTimePrivilege::restore() noexcept
{
    if (changed_ && token_ != nullptr)
    {
        AdjustTokenPrivileges(token_, FALSE, &previous_, previous_size_, nullptr, nullptr);
        changed_ = false;
    }
    if (token_ != nullptr)
    {
        CloseHandle(token_);
        token_ = nullptr;
    }
    previous_size_ = 0;
}

bool NtpSystemTimePrivilege::enable(DWORD* win_error) noexcept
{
    if (win_error != nullptr)
        *win_error = 0;
    restore();
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
    {
        if (win_error != nullptr)
            *win_error = GetLastError();
        return false;
    }
    LUID luid{};
    if (!LookupPrivilegeValueW(nullptr, SE_SYSTEMTIME_NAME, &luid))
    {
        if (win_error != nullptr)
            *win_error = GetLastError();
        CloseHandle(token);
        return false;
    }
    TOKEN_PRIVILEGES requested{};
    requested.PrivilegeCount = 1;
    requested.Privileges[0].Luid = luid;
    requested.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    TOKEN_PRIVILEGES previous{};
    DWORD previous_size = 0;
    SetLastError(ERROR_SUCCESS);
    const BOOL adjusted = AdjustTokenPrivileges(token, FALSE, &requested, sizeof(previous),
                                                 &previous, &previous_size);
    const DWORD adjust_error = GetLastError();
    if (!adjusted || adjust_error == ERROR_NOT_ALL_ASSIGNED)
    {
        if (win_error != nullptr)
            *win_error = adjust_error == ERROR_NOT_ALL_ASSIGNED ? ERROR_PRIVILEGE_NOT_HELD :
                (adjust_error != 0 ? adjust_error : ERROR_GEN_FAILURE);
        CloseHandle(token);
        return false;
    }
    token_ = token;
    previous_ = previous;
    previous_size_ = previous_size;
    changed_ = true;
    return true;
}

bool ntp_set_system_clock(double offset_ms, DWORD* win_error) noexcept
{
    if (win_error != nullptr)
        *win_error = 0;
    if (!std::isfinite(offset_ms))
    {
        if (win_error != nullptr)
            *win_error = ERROR_INVALID_PARAMETER;
        return false;
    }
    const uint64_t now = now_utc_filetime();
    const long double target_ticks =
        static_cast<long double>(now) + static_cast<long double>(offset_ms) * 10000.0L;
    if (target_ticks < 0.0L || target_ticks > static_cast<long double>(UINT64_MAX))
    {
        if (win_error != nullptr)
            *win_error = ERROR_INVALID_PARAMETER;
        return false;
    }
    const uint64_t ticks = static_cast<uint64_t>(target_ticks);
    FILETIME ft{};
    ft.dwLowDateTime = static_cast<DWORD>(ticks & 0xffffffffULL);
    ft.dwHighDateTime = static_cast<DWORD>(ticks >> 32);
    SYSTEMTIME utc{};
    if (!FileTimeToSystemTime(&ft, &utc))
    {
        if (win_error != nullptr)
            *win_error = GetLastError();
        return false;
    }
    NtpSystemTimePrivilege privilege;
    DWORD privilege_error = 0;
    if (!privilege.enable(&privilege_error))
    {
        if (win_error != nullptr)
            *win_error = privilege_error;
        return false;
    }
    if (!SetSystemTime(&utc))
    {
        if (win_error != nullptr)
            *win_error = GetLastError();
        return false;
    }
    return true;
}

bool ntp_is_elevated() noexcept
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
        return false;
    TOKEN_ELEVATION elevation{};
    DWORD returned = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &returned);
    CloseHandle(token);
    return ok != FALSE && elevation.TokenIsElevated != 0;
}
