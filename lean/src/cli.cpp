// ntpclient-cli: headless test/diagnostic front end for the lean NTP core.
#include "ntp_core.h"
#include "leo_experimental.h"
#if NTP_LEO_ENABLED
#include "gpsdo.h"
#include "nmea.h"
#endif

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace
{
std::atomic<uint64_t> g_cancel_generation{0};

BOOL WINAPI ctrl_handler(DWORD type)
{
    (void)type;
    g_cancel_generation.store(1, std::memory_order_relaxed);
    return TRUE;
}

void print_usage()
{
#if NTP_LEO_ENABLED
    std::printf(
        "Usage: ntpclient-cli-LeoExperimental [options]\n"
        "  --server <host>    NTP server name or address (default 192.168.1.127)\n"
        "  --count <n>        NTP queries / GPSDO pulses / NMEA RMC samples; 0 = until Ctrl+C (default 1)\n"
        "  --interval <ms>    Delay between NTP queries (default 2000)\n"
        "  --timeout <ms>     NTP reply timeout / GPSDO discovery wait (default 3000)\n"
        "  --jitter-window <n> NTP jitter window in samples (default 100, range 2..2000)\n"
        "  --sync             Set the UTC clock after each good NTP reply (admin)\n"
        "  --gpsdo            Read Leo Bodnar Mini GPSDO UBX time pulses instead of NTP (experimental)\n"
        "  --nmea             Read Leo Bodnar Mini v1.20+ NMEA stats instead of NTP (experimental)\n"
        "  --help             Show this help\n");
#else
    std::printf(
        "Usage: ntpclient-cli [options]\n"
        "  --server <host>    NTP server name or address (default 192.168.1.127)\n"
        "  --count <n>        NTP queries; 0 = until Ctrl+C (default 1)\n"
        "  --interval <ms>    Delay between NTP queries (default 2000)\n"
        "  --timeout <ms>     NTP reply timeout (default 3000)\n"
        "  --jitter-window <n> NTP jitter window in samples (default 100, range 2..2000)\n"
        "  --sync             Set the UTC clock after each good NTP reply (admin)\n"
        "  --help             Show this help\n");
#endif
}

bool parse_number(const wchar_t* text, unsigned long minimum, unsigned long maximum,
                  unsigned long& value)
{
    if (text == nullptr || text[0] == L'\0')
        return false;
    wchar_t* end = nullptr;
    errno = 0;
    const unsigned long parsed = std::wcstoul(text, &end, 10);
    if (errno != 0 || end == text || *end != L'\0' || parsed < minimum || parsed > maximum)
        return false;
    value = parsed;
    return true;
}

void format_local_time(uint64_t utc_filetime, char* buffer, size_t size)
{
    FILETIME utc{};
    utc.dwLowDateTime = static_cast<DWORD>(utc_filetime & 0xffffffffULL);
    utc.dwHighDateTime = static_cast<DWORD>(utc_filetime >> 32);
    FILETIME local{};
    SYSTEMTIME st{};
    if (FileTimeToLocalFileTime(&utc, &local) == FALSE ||
        FileTimeToSystemTime(&local, &st) == FALSE)
    {
        std::snprintf(buffer, size, "----/--/-- --:--:--.---");
        return;
    }
    std::snprintf(buffer, size, "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                  st.wMilliseconds);
}

void wait_interruptible(unsigned interval_ms)
{
    for (unsigned waited = 0; waited < interval_ms; )
    {
        if (g_cancel_generation.load(std::memory_order_relaxed) != 0)
            break;
        const unsigned slice = (interval_ms - waited) < 50 ? (interval_ms - waited) : 50;
        Sleep(slice);
        waited += slice;
    }
}

#if NTP_LEO_ENABLED
void format_gpsdo_utc(int64_t unix_ns, char* buffer, size_t size)
{
    int64_t seconds = unix_ns / 1000000000LL;
    int64_t nanos = unix_ns % 1000000000LL;
    if (nanos < 0)
    {
        nanos += 1000000000LL;
        --seconds;
    }
    const int64_t ticks = (seconds + 11644473600LL) * 10000000LL + nanos / 100LL;
    FILETIME file_time{};
    SYSTEMTIME st{};
    if (ticks < 0)
    {
        std::snprintf(buffer, size, "----/--/-- --:--:--.---");
        return;
    }
    const uint64_t u = static_cast<uint64_t>(ticks);
    file_time.dwLowDateTime = static_cast<DWORD>(u & 0xffffffffULL);
    file_time.dwHighDateTime = static_cast<DWORD>(u >> 32);
    if (!FileTimeToSystemTime(&file_time, &st))
    {
        std::snprintf(buffer, size, "----/--/-- --:--:--.---");
        return;
    }
    std::snprintf(buffer, size, "%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                  st.wMilliseconds);
}

struct CliGpsDoContext
{
    unsigned long count = 1;
    unsigned long pulses = 0;
    std::atomic<bool> done{false};
    std::atomic<bool> saw_device{false};
};

void gpsdo_cli_callback(void* context, const GpsDoState& state, unsigned events)
{
    CliGpsDoContext* cli = static_cast<CliGpsDoContext*>(context);
    if (g_cancel_generation.load(std::memory_order_relaxed) != 0)
        return;
    if ((events & GPSDO_EVENT_DISCONNECTED) != 0)
    {
        if (!cli->saw_device.load(std::memory_order_acquire))
            std::fprintf(stderr, "gpsdo: %ls (waiting)\n", state.message);
        return;
    }
    if ((events & GPSDO_EVENT_CONNECTED) != 0)
    {
        cli->saw_device.store(true, std::memory_order_release);
        std::printf("device: %ls [%ls] fw %X.%02X  output=%.3f MHz%s  PLL=%s\n",
                    state.product[0] != L'\0' ? state.product : L"Leo Bodnar Mini GPS",
                    state.serial,
                    (state.firmware_raw >> 8) & 0xffU, state.firmware_raw & 0xffU,
                    static_cast<double>(state.output_hz) / 1000000.0,
                    state.output_enabled ? "" : " (disabled)",
                    state.pll_locked ? "locked" : "UNLOCKED");
        std::fflush(stdout);
    }
    if ((events & GPSDO_EVENT_PULSE) != 0 && state.pulse.valid && state.pulse.utc_valid &&
        state.utc_valid && state.fix_ok)
    {
        char utc[48] = {};
        char qerr[40] = {};
        format_gpsdo_utc(state.pulse.utc_unix_ns, utc, sizeof(utc));
        if (state.pulse.qerr_valid)
            std::snprintf(qerr, sizeof(qerr), "%.1f ps", static_cast<double>(state.pulse.qerr_ps));
        else
            std::snprintf(qerr, sizeof(qerr), "invalid");
        std::printf("pulse: %s UTC  qErr=%s  tAcc=%u ns  fix=%ls (%u sats)\n",
                    utc, qerr, state.time_acc_ns, gpsdo_fix_text(state.fix_type),
                    static_cast<unsigned>(state.satellites));
        std::fflush(stdout);
        ++cli->pulses;
        if (cli->count != 0 && cli->pulses >= cli->count)
            cli->done.store(true, std::memory_order_release);
    }
}

struct CliNmeaContext
{
    unsigned long count = 1;
    unsigned long printed = 0;
    std::atomic<bool> done{false};
    std::atomic<bool> saw_device{false};
    uint64_t last_rmc_filetime = 0;
};

void nmea_cli_callback(void* context, const NmeaState& state, unsigned events)
{
    CliNmeaContext* cli = static_cast<CliNmeaContext*>(context);
    if (g_cancel_generation.load(std::memory_order_relaxed) != 0)
        return;
    if ((events & NMEA_EVENT_DISCONNECTED) != 0)
    {
        if (!cli->saw_device.load(std::memory_order_acquire))
            std::fprintf(stderr, "nmea: %ls (waiting)\n", state.message);
        return;
    }
    if ((events & NMEA_EVENT_CONNECTED) != 0)
    {
        cli->saw_device.store(true, std::memory_order_release);
        std::printf("device: %ls  NMEA 0183 over USB CDC  (firmware v1.20+)\n",
                    state.port_name);
        std::fflush(stdout);
    }
    if (!state.rmc_valid || state.rmc_received_filetime == 0 ||
        state.rmc_received_filetime == cli->last_rmc_filetime)
        return;
    cli->last_rmc_filetime = state.rmc_received_filetime;

    char utc[48] = {};
    format_gpsdo_utc(state.rmc_utc_unix_ns, utc, sizeof(utc));
    std::printf("NMEA %ls  talker %s (%ls)  RMC %c/%ls  %s UTC",
                state.port_name, state.talker, nmea_talker_name(state.talker),
                state.rmc_status, nmea_mode_text(state.rmc_mode), utc);
    std::printf("  receipt %+.1f ms  sentences %llu checksum-errors %llu\n",
                state.receipt_offset_ms,
                static_cast<unsigned long long>(state.accepted_sentences),
                static_cast<unsigned long long>(state.checksum_errors));
    std::fflush(stdout);
    ++cli->printed;
        if (cli->count != 0 && cli->printed >= cli->count)
            cli->done.store(true, std::memory_order_release);
}
#endif

} // namespace

int wmain(int argc, wchar_t** argv)
{
    SetConsoleOutputCP(CP_UTF8);
    wchar_t server[256] = L"192.168.1.127";
    unsigned long count = 1;
    unsigned long interval_ms = 2000;
    unsigned long timeout_ms = NTP_DEFAULT_TIMEOUT_MS;
    unsigned long jitter_window = NTP_JITTER_WINDOW;
    bool sync = false;
#if NTP_LEO_ENABLED
    bool gpsdo_mode = false;
    bool nmea_mode = false;
#endif

    for (int i = 1; i < argc; ++i)
    {
        if (std::wcscmp(argv[i], L"--help") == 0 || std::wcscmp(argv[i], L"-h") == 0)
        {
            print_usage();
            return 0;
        }
        else if (std::wcscmp(argv[i], L"--sync") == 0)
        {
            sync = true;
        }
#if NTP_LEO_ENABLED
        else if (std::wcscmp(argv[i], L"--gpsdo") == 0)
        {
            gpsdo_mode = true;
        }
        else if (std::wcscmp(argv[i], L"--nmea") == 0)
        {
            nmea_mode = true;
        }
#endif
        else if (std::wcscmp(argv[i], L"--server") == 0)
        {
            if (i + 1 >= argc || std::wcslen(argv[i + 1]) == 0 || std::wcslen(argv[i + 1]) >= 256)
            {
                std::fprintf(stderr, "error: --server needs a non-empty host name (under 256 characters)\n");
                return 2;
            }
            std::wcscpy(server, argv[++i]);
        }
        else if (std::wcscmp(argv[i], L"--count") == 0 ||
                 std::wcscmp(argv[i], L"--interval") == 0 ||
                 std::wcscmp(argv[i], L"--timeout") == 0 ||
                 std::wcscmp(argv[i], L"--jitter-window") == 0)
        {
            if (i + 1 >= argc)
            {
                std::fprintf(stderr, "error: %ls needs a number\n", argv[i]);
                return 2;
            }
            unsigned long value = 0;
            bool ok = false;
            if (std::wcscmp(argv[i], L"--count") == 0)
                ok = parse_number(argv[i + 1], 0, 1000000, value);
            else if (std::wcscmp(argv[i], L"--interval") == 0)
                ok = parse_number(argv[i + 1], 1, 86400000, value);
            else if (std::wcscmp(argv[i], L"--jitter-window") == 0)
                ok = parse_number(argv[i + 1], 2, NTP_JITTER_WINDOW_MAX, value);
            else
                ok = parse_number(argv[i + 1], 1, 60000, value);
            if (!ok)
            {
                std::fprintf(stderr, "error: invalid value for %ls\n", argv[i]);
                return 2;
            }
            if (std::wcscmp(argv[i], L"--count") == 0)
                count = value;
            else if (std::wcscmp(argv[i], L"--interval") == 0)
                interval_ms = value;
            else if (std::wcscmp(argv[i], L"--jitter-window") == 0)
                jitter_window = value;
            else
                timeout_ms = value;
            ++i;
        }
        else
        {
            std::fprintf(stderr, "error: unknown option %ls\n", argv[i]);
            print_usage();
            return 2;
        }
    }

#if NTP_LEO_ENABLED
    if (gpsdo_mode && sync)
    {
        std::fprintf(stderr, "error: --sync is only available in NTP mode; use the GUI for GPSDO clock sync\n");
        return 2;
    }
    if (nmea_mode && sync)
    {
        std::fprintf(stderr, "error: --sync is only available in NTP mode; NMEA monitoring is read-only\n");
        return 2;
    }
    if (gpsdo_mode && nmea_mode)
    {
        std::fprintf(stderr, "error: --gpsdo and --nmea are separate diagnostic modes\n");
        return 2;
    }
#endif

    SetConsoleCtrlHandler(ctrl_handler, TRUE);
#if NTP_LEO_ENABLED
    if (gpsdo_mode)
    {
        CliGpsDoContext context;
        context.count = count;
        GpsDoMonitor monitor;
        if (!monitor.start(gpsdo_cli_callback, &context))
        {
            std::fprintf(stderr, "error: could not start the GPSDO monitor thread\n");
            return 1;
        }
        const ULONGLONG started = GetTickCount64();
        bool discovery_timed_out = false;
        while (!context.done.load(std::memory_order_acquire) &&
               g_cancel_generation.load(std::memory_order_relaxed) == 0)
        {
            Sleep(25);
            if (!context.saw_device.load(std::memory_order_acquire) &&
                GetTickCount64() - started >= timeout_ms)
            {
                discovery_timed_out = true;
                break;
            }
        }
        monitor.stop();
        if (g_cancel_generation.load(std::memory_order_relaxed) != 0)
        {
            std::printf("Cancelled.\n");
            return 130;
        }
        if (discovery_timed_out)
        {
            std::fprintf(stderr, "error: no Leo Bodnar Mini GPSDO found within %lu ms\n", timeout_ms);
            return 1;
        }
        return 0;
    }

    if (nmea_mode)
    {
        CliNmeaContext context;
        context.count = count;
        NmeaMonitor monitor;
        if (!monitor.start(nmea_cli_callback, &context))
        {
            std::fprintf(stderr, "error: could not start the NMEA monitor thread\n");
            return 1;
        }
        const ULONGLONG started = GetTickCount64();
        bool discovery_timed_out = false;
        while (!context.done.load(std::memory_order_acquire) &&
               g_cancel_generation.load(std::memory_order_relaxed) == 0)
        {
            Sleep(25);
            if (!context.saw_device.load(std::memory_order_acquire) &&
                GetTickCount64() - started >= timeout_ms)
            {
                discovery_timed_out = true;
                break;
            }
        }
        monitor.stop();
        if (g_cancel_generation.load(std::memory_order_relaxed) != 0)
        {
            std::printf("Cancelled.\n");
            return 130;
        }
        if (discovery_timed_out)
        {
            std::fprintf(stderr, "error: no Leo Bodnar Mini NMEA CDC port found within %lu ms\n", timeout_ms);
            return 1;
        }
        return 0;
    }

#endif
    NtpClient client;
    client.set_jitter_window(static_cast<int>(jitter_window));
    unsigned long completed = 0;
    for (;;)
    {
        const NtpQueryResult result = client.query(server, static_cast<unsigned>(timeout_ms),
                                                    &g_cancel_generation, 0);
        if (result.status == NtpQueryStatus::Cancelled)
        {
            std::printf("Cancelled.\n");
            return 130;
        }
        if (result.status != NtpQueryStatus::Ok)
        {
            std::fprintf(stderr, "error: %ls: %ls\n", ntp_status_text(result.status), result.detail);
            return 1;
        }

        char local_time[40] = {};
        format_local_time(result.sample.server_time_filetime, local_time, sizeof(local_time));
        std::printf("%s  offset=%.3f ms  delay=%.3f ms  jitter=%.3f ms  delta=%.3f ms  stratum=%u\n",
                    local_time, result.sample.offset_ms, result.sample.delay_ms,
                    result.sample.jitter_ms, result.sample.delta_ms, result.sample.stratum);
        std::fflush(stdout);

        if (sync)
        {
            DWORD error = 0;
            if (!ntp_set_system_clock(result.sample.offset_ms, &error))
            {
                std::fprintf(stderr, "error: could not set the system clock (Windows error %lu); run as administrator\n",
                             static_cast<unsigned long>(error));
                return 3;
            }
            std::printf("clock: synchronized (UTC)\n");
            std::fflush(stdout);
        }

        ++completed;
        if (count != 0 && completed >= count)
            break;
        wait_interruptible(static_cast<unsigned>(interval_ms));
        if (g_cancel_generation.load(std::memory_order_relaxed) != 0)
        {
            std::printf("Cancelled.\n");
            return 130;
        }
    }
    return 0;
}
