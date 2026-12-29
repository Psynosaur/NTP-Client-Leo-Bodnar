#include "nmea.h"
#include "ntp_core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <setupapi.h>
#include <process.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <new>

namespace
{
constexpr DWORD kReconnectGapMs = 1500;
constexpr uint64_t kTalkerFailoverMs = 3000;
constexpr int kMaxFields = 40;
constexpr int64_t kNanosecondsPerSecond = 1000000000LL;
constexpr int64_t kNanosecondsPerDay = 86400LL * kNanosecondsPerSecond;
constexpr uint64_t kUnixEpochFiletime = 116444736000000000ULL;

// GUID_DEVCLASS_PORTS. Defining it locally avoids a dependency on a GUID
// import library from the MinGW build.
const GUID kPortsClassGuid =
    {0x4d36e978, 0xe325, 0x11ce, {0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18}};

bool ascii_digit(char c) noexcept
{
    return c >= '0' && c <= '9';
}

bool ascii_upper(char c) noexcept
{
    return c >= 'A' && c <= 'Z';
}

bool parse_uint(const char* text, size_t length, unsigned& value) noexcept
{
    if (text == nullptr || length == 0 || length > 9)
        return false;
    unsigned result = 0;
    for (size_t i = 0; i < length; ++i)
    {
        if (!ascii_digit(text[i]))
            return false;
        result = result * 10U + static_cast<unsigned>(text[i] - '0');
    }
    value = result;
    return true;
}

bool parse_decimal(const char* text, size_t length, double& value) noexcept
{
    if (text == nullptr || length == 0 || length > 20)
        return false;
    size_t index = 0;
    bool negative = false;
    if (text[index] == '-' || text[index] == '+')
    {
        negative = text[index] == '-';
        ++index;
    }
    if (index >= length)
        return false;
    bool saw_digit = false;
    bool saw_dot = false;
    double result = 0.0;
    double scale = 0.1;
    for (; index < length; ++index)
    {
        const char c = text[index];
        if (ascii_digit(c))
        {
            saw_digit = true;
            if (!saw_dot)
                result = result * 10.0 + static_cast<double>(c - '0');
            else
            {
                result += static_cast<double>(c - '0') * scale;
                scale *= 0.1;
            }
        }
        else if (c == '.' && !saw_dot)
        {
            saw_dot = true;
        }
        else
        {
            return false;
        }
    }
    if (!saw_digit || !std::isfinite(result))
        return false;
    value = negative ? -result : result;
    return true;
}

bool is_leap_year(int year) noexcept
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

unsigned days_in_month(unsigned year, unsigned month) noexcept
{
    static const unsigned days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12)
        return 0;
    return month == 2 && is_leap_year(static_cast<int>(year)) ? 29U : days[month - 1];
}

int64_t days_from_civil(int year, unsigned month, unsigned day) noexcept
{
    year -= month <= 2 ? 1 : 0;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153U * (month + (month > 2 ? -3 : 9)) + 2U) / 5U + day - 1U;
    const unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return static_cast<int64_t>(era) * 146097LL + static_cast<int64_t>(doe) - 719468LL;
}

bool valid_date_fields(unsigned year, unsigned month, unsigned day) noexcept
{
    return year >= 1980 && year <= 2099 && month >= 1 && month <= 12 &&
           day >= 1 && day <= days_in_month(year, month);
}

int64_t utc_unix_ns(const NmeaDate& date, const NmeaTime& time) noexcept
{
    return days_from_civil(static_cast<int>(date.year), date.month, date.day) * 86400LL *
               kNanosecondsPerSecond +
           time.ns_of_day;
}

bool parse_time_field(const char* text, size_t length, NmeaTime& time) noexcept
{
    if (text == nullptr || length < 6 || !ascii_digit(text[0]) || !ascii_digit(text[1]) ||
        !ascii_digit(text[2]) || !ascii_digit(text[3]) || !ascii_digit(text[4]) ||
        !ascii_digit(text[5]))
        return false;
    const unsigned hour = static_cast<unsigned>((text[0] - '0') * 10 + (text[1] - '0'));
    const unsigned minute = static_cast<unsigned>((text[2] - '0') * 10 + (text[3] - '0'));
    const unsigned second = static_cast<unsigned>((text[4] - '0') * 10 + (text[5] - '0'));
    if (hour > 23 || minute > 59 || second > 59)
        return false;
    int64_t fraction_ns = 0;
    if (length > 6)
    {
        if (text[6] != '.' || length == 7 || length - 7 > 6)
            return false;
        for (size_t i = 7; i < length; ++i)
        {
            if (!ascii_digit(text[i]))
                return false;
            fraction_ns = fraction_ns * 10 + static_cast<int64_t>(text[i] - '0');
        }
        for (size_t i = length - 7; i < 9; ++i)
            fraction_ns *= 10;
    }
    time.hour = hour;
    time.minute = minute;
    time.second = second;
    time.nanosecond = fraction_ns;
    time.ns_of_day = static_cast<int64_t>(hour) * 3600LL * kNanosecondsPerSecond +
                     static_cast<int64_t>(minute) * 60LL * kNanosecondsPerSecond +
                     static_cast<int64_t>(second) * kNanosecondsPerSecond + fraction_ns;
    time.valid = true;
    return true;
}

bool parse_rmc_date(const char* text, size_t length, NmeaDate& date) noexcept
{
    if (text == nullptr || length != 6)
        return false;
    unsigned day = 0, month = 0, year_two_digits = 0;
    if (!parse_uint(text, 2, day) || !parse_uint(text + 2, 2, month) ||
        !parse_uint(text + 4, 2, year_two_digits))
        return false;
    // RMC has only a two-digit year. Use the usual 1980..2079 century pivot.
    const unsigned year = year_two_digits >= 80 ? 1900U + year_two_digits :
                                                     2000U + year_two_digits;
    if (!valid_date_fields(year, month, day))
        return false;
    date.year = year;
    date.month = month;
    date.day = day;
    date.valid = true;
    return true;
}

bool parse_zda_date(const char* day_text, size_t day_length,
                    const char* month_text, size_t month_length,
                    const char* year_text, size_t year_length,
                    NmeaDate& date) noexcept
{
    unsigned day = 0, month = 0, year = 0;
    if (!parse_uint(day_text, day_length, day) || !parse_uint(month_text, month_length, month) ||
        !parse_uint(year_text, year_length, year) ||
        !valid_date_fields(year, month, day))
        return false;
    date.year = year;
    date.month = month;
    date.day = day;
    date.valid = true;
    return true;
}

bool parse_nmea_coordinate(const char* text, size_t length, char hemisphere,
                           bool latitude, double& value) noexcept
{
    if (text == nullptr || length < 4 || length > 18)
        return false;
    const size_t degree_digits = latitude ? 2U : 3U;
    size_t dot = length;
    for (size_t i = 0; i < length; ++i)
    {
        if (text[i] == '.')
        {
            if (dot != length)
                return false;
            dot = i;
        }
        else if (!ascii_digit(text[i]))
        {
            return false;
        }
    }
    const size_t integer_digits = dot;
    if (integer_digits != degree_digits + 2U)
        return false;
    unsigned degrees = 0, whole_minutes = 0;
    if (!parse_uint(text, degree_digits, degrees) ||
        !parse_uint(text + degree_digits, 2, whole_minutes))
        return false;
    double fraction = 0.0;
    if (dot < length)
    {
        if (dot + 1 >= length || length - dot - 1 > 8)
            return false;
        double scale = 0.1;
        for (size_t i = dot + 1; i < length; ++i)
        {
            if (!ascii_digit(text[i]))
                return false;
            fraction += static_cast<double>(text[i] - '0') * scale;
            scale *= 0.1;
        }
    }
    const double minutes = static_cast<double>(whole_minutes) + fraction;
    const double limit = latitude ? 90.0 : 180.0;
    if (minutes >= 60.0 || static_cast<double>(degrees) > limit ||
        (static_cast<double>(degrees) == limit && minutes > 0.0))
        return false;
    const char positive = latitude ? 'N' : 'E';
    const char negative = latitude ? 'S' : 'W';
    if (hemisphere != positive && hemisphere != negative)
        return false;
    value = static_cast<double>(degrees) + minutes / 60.0;
    if (hemisphere == negative)
        value = -value;
    return true;
}

bool formatter_is(const char* formatter, const char* expected) noexcept
{
    return std::memcmp(formatter, expected, 3) == 0;
}

NmeaKind kind_from_formatter(const char* formatter) noexcept
{
    if (formatter_is(formatter, "RMC")) return NmeaKind::RMC;
    if (formatter_is(formatter, "GGA")) return NmeaKind::GGA;
    if (formatter_is(formatter, "ZDA")) return NmeaKind::ZDA;
    if (formatter_is(formatter, "GLL")) return NmeaKind::GLL;
    if (formatter_is(formatter, "VTG")) return NmeaKind::VTG;
    if (formatter_is(formatter, "GSA")) return NmeaKind::GSA;
    if (formatter_is(formatter, "GSV")) return NmeaKind::GSV;
    return NmeaKind::Other;
}

bool is_gnss_talker(const char talker[2]) noexcept
{
    static const char* const allowed[] = {"GP", "GL", "GA", "GB", "GI", "GQ", "GN"};
    for (const char* candidate : allowed)
    {
        if (talker[0] == candidate[0] && talker[1] == candidate[1])
            return true;
    }
    return false;
}

bool mode_is_valid(char mode) noexcept
{
    return mode == 0 || mode == 'A' || mode == 'D' || mode == 'F' || mode == 'P' ||
           mode == 'R';
}

bool nav_status_is_valid(char status) noexcept
{
    return status == 0 || status == 'S' || status == 'C' || status == 'U';
}

void decode_rmc(const char* const* fields, const size_t* lengths, int count,
                NmeaDecoded& decoded) noexcept
{
    if (count < 11)
        return;
    parse_time_field(fields[0], lengths[0], decoded.time);
    parse_rmc_date(fields[8], lengths[8], decoded.date);
    if (lengths[1] == 1)
        decoded.rmc_status = fields[1][0];
    if (count >= 12 && lengths[11] > 0)
    {
        if (lengths[11] != 1)
            return;
        decoded.rmc_mode = fields[11][0];
    }
    if (count >= 13 && lengths[12] > 0)
    {
        if (lengths[12] != 1)
            return;
        decoded.rmc_nav_status = fields[12][0];
    }
    if (decoded.time.valid && decoded.date.valid)
        decoded.utc_unix_ns = utc_unix_ns(decoded.date, decoded.time);

    double latitude = 0.0, longitude = 0.0;
    if (lengths[3] == 1 && lengths[5] == 1 &&
        parse_nmea_coordinate(fields[2], lengths[2], fields[3][0], true, latitude) &&
        parse_nmea_coordinate(fields[4], lengths[4], fields[5][0], false, longitude))
    {
        decoded.has_position = true;
        decoded.latitude_deg = latitude;
        decoded.longitude_deg = longitude;
    }
    decoded.data_valid = decoded.time.valid && decoded.date.valid && decoded.has_position &&
                         decoded.rmc_status == 'A' && mode_is_valid(decoded.rmc_mode) &&
                         nav_status_is_valid(decoded.rmc_nav_status);
}

void decode_gga(const char* const* fields, const size_t* lengths, int count,
                NmeaDecoded& decoded) noexcept
{
    if (count < 14)
        return;
    parse_time_field(fields[0], lengths[0], decoded.time);
    unsigned quality = 0;
    if (parse_uint(fields[5], lengths[5], quality) && quality <= 8)
        decoded.gga_quality = quality;
    unsigned satellites = 0;
    if (parse_uint(fields[6], lengths[6], satellites) && satellites <= 999)
        decoded.gga_satellites = satellites;
    double hdop = 0.0;
    if (lengths[7] > 0 && parse_decimal(fields[7], lengths[7], hdop) && hdop >= 0.0)
    {
        decoded.has_hdop = true;
        decoded.hdop = hdop;
    }
    double latitude = 0.0, longitude = 0.0;
    if (lengths[2] == 1 && lengths[4] == 1 &&
        parse_nmea_coordinate(fields[1], lengths[1], fields[2][0], true, latitude) &&
        parse_nmea_coordinate(fields[3], lengths[3], fields[4][0], false, longitude))
    {
        decoded.has_position = true;
        decoded.latitude_deg = latitude;
        decoded.longitude_deg = longitude;
    }
    double altitude = 0.0, geoid = 0.0;
    if (lengths[8] > 0 && lengths[9] == 1 && fields[9][0] == 'M' &&
        parse_decimal(fields[8], lengths[8], altitude))
    {
        decoded.has_altitude = true;
        decoded.altitude_m = altitude;
    }
    if (lengths[10] > 0 && lengths[11] == 1 && fields[11][0] == 'M' &&
        parse_decimal(fields[10], lengths[10], geoid))
    {
        decoded.has_geoid_separation = true;
        decoded.geoid_separation_m = geoid;
    }
    decoded.data_valid = decoded.time.valid && decoded.has_position &&
                         decoded.gga_quality >= 1 && decoded.gga_quality <= 5;
}

void decode_zda(const char* const* fields, const size_t* lengths, int count,
                NmeaDecoded& decoded) noexcept
{
    if (count < 4)
        return;
    parse_time_field(fields[0], lengths[0], decoded.time);
    parse_zda_date(fields[1], lengths[1], fields[2], lengths[2], fields[3], lengths[3],
                   decoded.date);
    if (decoded.time.valid && decoded.date.valid)
    {
        decoded.utc_unix_ns = utc_unix_ns(decoded.date, decoded.time);
        decoded.data_valid = true;
    }
}

void set_text(wchar_t* destination, size_t capacity, const wchar_t* source) noexcept
{
    if (destination == nullptr || capacity == 0)
        return;
    if (source == nullptr)
        source = L"";
    std::wcsncpy(destination, source, capacity - 1);
    destination[capacity - 1] = L'\0';
}

double median_of(const double* values, int count) noexcept
{
    if (values == nullptr || count <= 0)
        return 0.0;
    double sorted[NMEA_RECEIPT_WINDOW] = {};
    if (count > NMEA_RECEIPT_WINDOW)
        count = NMEA_RECEIPT_WINDOW;
    std::memcpy(sorted, values, static_cast<size_t>(count) * sizeof(double));
    std::sort(sorted, sorted + count);
    const int middle = count / 2;
    return (count & 1) != 0 ? sorted[middle] : 0.5 * (sorted[middle - 1] + sorted[middle]);
}

void reset_talker_fields(NmeaState& state) noexcept
{
    state.rmc_seen = false;
    state.rmc_valid = false;
    state.rmc_status = 0;
    state.rmc_mode = 0;
    state.rmc_nav_status = 0;
    state.rmc_utc_unix_ns = 0;
    state.rmc_received_filetime = 0;
    state.rmc_received_tick = 0;
    state.receipt_offset_ms = 0.0;
    state.receipt_median_ms = 0.0;
    state.receipt_samples = 0;
    state.gga_seen = false;
    state.gga_valid = false;
    state.gga_quality = 0;
    state.gga_satellites = 0;
    state.has_hdop = false;
    state.hdop = 0.0;
    state.has_gga_position = false;
    state.latitude_deg = 0.0;
    state.longitude_deg = 0.0;
    state.has_gga_altitude = false;
    state.altitude_m = 0.0;
    state.has_geoid_separation = false;
    state.geoid_separation_m = 0.0;
    state.gga_time_of_day_ns = 0;
    state.gga_received_filetime = 0;
    state.gga_received_tick = 0;
    state.gga_matches_rmc = false;
}

bool contains_text(const wchar_t* haystack, const wchar_t* needle) noexcept
{
    return haystack != nullptr && needle != nullptr && std::wcsstr(haystack, needle) != nullptr;
}

bool find_lbe_cdc_port(wchar_t* port, size_t port_capacity, wchar_t* error,
                       size_t error_capacity) noexcept
{
    if (port == nullptr || port_capacity == 0)
        return false;
    port[0] = L'\0';
    set_text(error, error_capacity, L"NMEA virtual COM port not found (Mini firmware v1.20+ required).");
    HDEVINFO devices = SetupDiGetClassDevsW(&kPortsClassGuid, nullptr, nullptr, DIGCF_PRESENT);
    if (devices == INVALID_HANDLE_VALUE)
    {
        std::swprintf(error, error_capacity, L"NMEA serial enumeration failed (Windows error %lu).",
                      static_cast<unsigned long>(GetLastError()));
        return false;
    }
    bool found = false;
    for (DWORD index = 0; !found; ++index)
    {
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof(info);
        if (!SetupDiEnumDeviceInfo(devices, index, &info))
            break;
        wchar_t hardware[1024] = {};
        DWORD hardware_type = 0;
        if (!SetupDiGetDeviceRegistryPropertyW(devices, &info, SPDRP_HARDWAREID, &hardware_type,
                                                reinterpret_cast<PBYTE>(hardware),
                                                sizeof(hardware), nullptr))
            continue;
        bool leo = false;
        for (const wchar_t* id = hardware; *id != L'\0'; id += std::wcslen(id) + 1)
        {
            if (contains_text(id, L"VID_1DD2&PID_2211"))
            {
                leo = true;
                break;
            }
        }
        if (!leo)
            continue;
        HKEY key = SetupDiOpenDevRegKey(devices, &info, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
        if (key != INVALID_HANDLE_VALUE)
        {
            wchar_t name[32] = {};
            DWORD bytes = sizeof(name);
            DWORD name_type = 0;
            const LONG result = RegQueryValueExW(key, L"PortName", nullptr, &name_type,
                                                 reinterpret_cast<LPBYTE>(name), &bytes);
            RegCloseKey(key);
            if (result == ERROR_SUCCESS && name_type == REG_SZ &&
                _wcsnicmp(name, L"COM", 3) == 0 && ascii_digit(static_cast<char>(name[3])))
            {
                set_text(port, port_capacity, name);
                found = true;
                break;
            }
        }
        wchar_t friendly[256] = {};
        if (SetupDiGetDeviceRegistryPropertyW(devices, &info, SPDRP_FRIENDLYNAME, &hardware_type,
                                                reinterpret_cast<PBYTE>(friendly),
                                                sizeof(friendly), nullptr))
        {
            const wchar_t* open = std::wcsrchr(friendly, L'(');
            const wchar_t* close = open != nullptr ? std::wcsrchr(open, L')') : nullptr;
            if (open != nullptr && close != nullptr && close > open + 4 &&
                _wcsnicmp(open + 1, L"COM", 3) == 0)
            {
                const size_t count = static_cast<size_t>(close - open - 1);
                if (count < port_capacity)
                {
                    std::wmemcpy(port, open + 1, count);
                    port[count] = L'\0';
                    found = true;
                    break;
                }
            }
        }
    }
    SetupDiDestroyDeviceInfoList(devices);
    if (found)
        error[0] = L'\0';
    return found;
}

void publish(const NmeaCallback callback, void* context, const NmeaState& state,
             unsigned events) noexcept
{
    if (callback != nullptr)
        callback(context, state, events);
}

void wait_interruptible(const std::atomic<bool>& stop, unsigned milliseconds) noexcept
{
    for (unsigned waited = 0; waited < milliseconds && !stop.load(std::memory_order_acquire); )
    {
        const unsigned slice = std::min(50U, milliseconds - waited);
        Sleep(slice);
        waited += slice;
    }
}

bool configure_port(HANDLE port, wchar_t* error, size_t capacity) noexcept
{
    DCB dcb{};
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(port, &dcb))
    {
        std::swprintf(error, capacity, L"NMEA COM port configuration failed (Windows error %lu).",
                      static_cast<unsigned long>(GetLastError()));
        return false;
    }
    dcb.BaudRate = 9600;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDtrControl = DTR_CONTROL_DISABLE;
    dcb.fRtsControl = RTS_CONTROL_DISABLE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    if (!SetCommState(port, &dcb))
    {
        std::swprintf(error, capacity, L"NMEA COM port configuration failed (Windows error %lu).",
                      static_cast<unsigned long>(GetLastError()));
        return false;
    }
    // Use the documented immediate-return timeout combination: with bytes in
    // the buffer ReadFile returns immediately; with no bytes it waits for one
    // (and returns at once when it arrives), giving up after 1 ms. A zero
    // timeout spins; a large constant delays receipt on this USB CDC path.
    COMMTIMEOUTS timeouts{};
    timeouts.ReadIntervalTimeout = MAXDWORD;
    timeouts.ReadTotalTimeoutMultiplier = MAXDWORD;
    timeouts.ReadTotalTimeoutConstant = 1;
    if (!SetCommTimeouts(port, &timeouts))
    {
        std::swprintf(error, capacity, L"NMEA COM port timeout setup failed (Windows error %lu).",
                      static_cast<unsigned long>(GetLastError()));
        return false;
    }
    PurgeComm(port, PURGE_RXCLEAR | PURGE_TXCLEAR);
    return true;
}

struct NmeaMonitorImpl
{
    std::atomic<bool> stop{false};
    HANDLE thread = nullptr;
    NmeaCallback callback = nullptr;
    void* context = nullptr;
};

struct NmeaReadState
{
    NmeaAccumulator accumulator;
    NmeaFramer framer;
    uint64_t last_sentence_tick = 0;
};

unsigned __stdcall nmea_monitor_thread(void* parameter)
{
    NmeaMonitorImpl* impl = static_cast<NmeaMonitorImpl*>(parameter);
    NmeaState last_missing;
    bool last_was_missing = false;
    while (!impl->stop.load(std::memory_order_acquire))
    {
        wchar_t port[24] = {};
        wchar_t error[160] = {};
        if (!find_lbe_cdc_port(port, 24, error, 160))
        {
            NmeaState missing;
            set_text(missing.message, 160, error);
            if (!last_was_missing || std::wcscmp(last_missing.message, missing.message) != 0)
                publish(impl->callback, impl->context, missing, NMEA_EVENT_DISCONNECTED | NMEA_EVENT_STATUS);
            last_missing = missing;
            last_was_missing = true;
            wait_interruptible(impl->stop, kReconnectGapMs);
            continue;
        }
        last_was_missing = false;
        wchar_t path[40] = {};
        std::swprintf(path, 40, L"\\\\.\\%ls", port);
        const HANDLE handle = CreateFileW(path, GENERIC_READ, 0, nullptr, OPEN_EXISTING,
                                          FILE_FLAG_OVERLAPPED, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
        {
            NmeaState failed;
            set_text(failed.port_name, 24, port);
            const DWORD open_error = GetLastError();
            if (open_error == ERROR_ACCESS_DENIED)
                std::swprintf(failed.message, 160, L"%ls is in use or access was denied.", port);
            else
                std::swprintf(failed.message, 160, L"Cannot open %ls (Windows error %lu).", port,
                              static_cast<unsigned long>(open_error));
            publish(impl->callback, impl->context, failed, NMEA_EVENT_DISCONNECTED | NMEA_EVENT_STATUS);
            wait_interruptible(impl->stop, kReconnectGapMs);
            continue;
        }
        if (!configure_port(handle, error, 160))
        {
            CloseHandle(handle);
            NmeaState failed;
            set_text(failed.port_name, 24, port);
            set_text(failed.message, 160, error);
            publish(impl->callback, impl->context, failed, NMEA_EVENT_DISCONNECTED | NMEA_EVENT_STATUS);
            wait_interruptible(impl->stop, kReconnectGapMs);
            continue;
        }
        const HANDLE read_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (read_event == nullptr)
        {
            CloseHandle(handle);
            NmeaState failed;
            set_text(failed.port_name, 24, port);
            std::swprintf(failed.message, 160, L"NMEA receive event failed (Windows error %lu).",
                          static_cast<unsigned long>(GetLastError()));
            publish(impl->callback, impl->context, failed, NMEA_EVENT_DISCONNECTED | NMEA_EVENT_STATUS);
            wait_interruptible(impl->stop, kReconnectGapMs);
            continue;
        }

        NmeaReadState read_state;
        read_state.accumulator.reset();
        read_state.accumulator.state.connected = true;
        set_text(read_state.accumulator.state.port_name, 24, port);
        publish(impl->callback, impl->context, read_state.accumulator.state,
                NMEA_EVENT_CONNECTED | NMEA_EVENT_STATUS);

        bool leaving = false;
        DWORD read_error = 0;
        while (!leaving && !impl->stop.load(std::memory_order_acquire))
        {
            // Time-outs are ordinary completions, not errors. Check validity
            // age on every iteration; never rely only on the wait-timeout arm.
            {
                const uint64_t now_tick = GetTickCount64();
                const bool expired = read_state.accumulator.expire(now_tick);
                NmeaState& state = read_state.accumulator.state;
                bool idle = false;
                if (state.streaming && read_state.last_sentence_tick != 0 &&
                    now_tick - read_state.last_sentence_tick >= NMEA_STALE_AFTER_MS)
                {
                    read_state.accumulator.go_idle();
                    set_text(state.message, 160, L"COM port is open but no NMEA sentence is arriving.");
                    idle = true;
                }
                if (expired || idle)
                    publish(impl->callback, impl->context, state, NMEA_EVENT_STATUS);
            }
            OVERLAPPED overlapped{};
            overlapped.hEvent = read_event;
            ResetEvent(read_event);
            unsigned char bytes[512] = {};
            DWORD transferred = 0;
            read_error = 0;
            BOOL ok = ReadFile(handle, bytes, sizeof(bytes), &transferred, &overlapped);
            if (!ok)
            {
                read_error = GetLastError();
                if (read_error != ERROR_IO_PENDING)
                {
                    leaving = true;
                    break;
                }
                bool operation_done = false;
                while (!operation_done && !impl->stop.load(std::memory_order_acquire))
                {
                    const DWORD wait = WaitForSingleObject(read_event, 100);
                    if (wait == WAIT_OBJECT_0)
                    {
                        if (!GetOverlappedResult(handle, &overlapped, &transferred, FALSE))
                        {
                            read_error = GetLastError();
                            leaving = true;
                        }
                        operation_done = true;
                    }
                    else if (wait == WAIT_TIMEOUT)
                    {
                        // The read itself has a 1 ms time-out; a 100 ms wait is
                        // only a cancellation heartbeat and needs no work here.
                    }
                    else
                    {
                        read_error = GetLastError();
                        leaving = true;
                        operation_done = true;
                    }
                }
                if (impl->stop.load(std::memory_order_acquire))
                {
                    CancelIoEx(handle, &overlapped);
                    DWORD ignored = 0;
                    GetOverlappedResult(handle, &overlapped, &ignored, TRUE);
                    break;
                }
                if (leaving)
                    break;
            }

            if (transferred == 0)
                continue;
            const uint64_t received_filetime = ntp_now_utc_filetime();
            for (DWORD i = 0; i < transferred; ++i)
            {
                const char* sentence = nullptr;
                size_t sentence_length = 0;
                const NmeaFrameResult frame = read_state.framer.feed(
                    static_cast<char>(bytes[i]), sentence, sentence_length);
                if (frame == NmeaFrameResult::None)
                    continue;
                const uint64_t now_tick = GetTickCount64();
                read_state.last_sentence_tick = now_tick;
                if (frame == NmeaFrameResult::Complete)
                {
                    NmeaDecoded decoded;
                    const NmeaParseResult parsed = nmea_parse_sentence(sentence, sentence_length, decoded);
                    switch (parsed)
                    {
                    case NmeaParseResult::Ok:
                        read_state.accumulator.observe(decoded, received_filetime, now_tick);
                        break;
                    case NmeaParseResult::BadChecksum:
                        read_state.accumulator.note_checksum_error(now_tick);
                        break;
                    case NmeaParseResult::IgnoredTalker:
                        read_state.accumulator.note_ignored_talker(now_tick);
                        break;
                    default:
                        read_state.accumulator.note_malformed(now_tick);
                        break;
                    }
                }
                else
                {
                    read_state.accumulator.note_malformed(now_tick);
                }
                publish(impl->callback, impl->context, read_state.accumulator.state,
                        NMEA_EVENT_SENTENCE);
            }
        }

        if (!impl->stop.load(std::memory_order_acquire))
        {
            read_state.accumulator.go_idle();
            NmeaState failed = read_state.accumulator.state;
            failed.connected = false;
            if (read_error == ERROR_ACCESS_DENIED)
                std::swprintf(failed.message, 160, L"%ls is in use or access was denied.", port);
            else if (read_error == ERROR_OPERATION_ABORTED)
                std::swprintf(failed.message, 160, L"NMEA read was cancelled for %ls.", port);
            else
                std::swprintf(failed.message, 160, L"NMEA read from %ls failed (Windows error %lu).",
                              port, static_cast<unsigned long>(read_error));
            publish(impl->callback, impl->context, failed, NMEA_EVENT_DISCONNECTED | NMEA_EVENT_STATUS);
        }
        CloseHandle(read_event);
        CloseHandle(handle);
        if (!impl->stop.load(std::memory_order_acquire))
            wait_interruptible(impl->stop, kReconnectGapMs);
    }
    return 0;
}

} // namespace

void NmeaFramer::reset() noexcept
{
    buffer_[0] = '\0';
    length_ = 0;
    active_ = false;
    overflow_ = false;
}

NmeaFrameResult NmeaFramer::feed(char c, const char*& sentence, size_t& length) noexcept
{
    sentence = nullptr;
    length = 0;
    if (c == '$')
    {
        buffer_[0] = '$';
        length_ = 1;
        active_ = true;
        overflow_ = false;
        return NmeaFrameResult::None;
    }
    if (!active_)
        return NmeaFrameResult::None;
    if (length_ < NMEA_MAX_SENTENCE_LENGTH)
        buffer_[length_++] = c;
    else
        overflow_ = true;
    if (c != '\n')
        return NmeaFrameResult::None;
    const bool too_long = overflow_;
    const size_t got = length_;
    active_ = false;
    overflow_ = false;
    if (too_long)
        return NmeaFrameResult::TooLong;
    if (got < 2 || buffer_[got - 2] != '\r')
        return NmeaFrameResult::Malformed;
    buffer_[got] = '\0';
    sentence = buffer_;
    length = got;
    return NmeaFrameResult::Complete;
}

NmeaParseResult nmea_parse_sentence(const char* sentence, size_t length,
                                    NmeaDecoded& decoded) noexcept
{
    decoded = NmeaDecoded{};
    if (sentence == nullptr || length < 10 || length > NMEA_MAX_SENTENCE_LENGTH ||
        sentence[0] != '$' || sentence[length - 2] != '\r' || sentence[length - 1] != '\n')
        return NmeaParseResult::Malformed;
    const size_t star = length - 5;
    if (sentence[star] != '*' || star < 7 ||
        !isxdigit(static_cast<unsigned char>(sentence[length - 4])) ||
        !isxdigit(static_cast<unsigned char>(sentence[length - 3])))
        return NmeaParseResult::Malformed;
    uint8_t checksum = 0;
    for (size_t i = 1; i < star; ++i)
    {
        const unsigned char c = static_cast<unsigned char>(sentence[i]);
        if (c < 0x20 || c > 0x7e || c == '$' || c == '*')
            return NmeaParseResult::Malformed;
        checksum ^= static_cast<uint8_t>(c);
    }
    auto hex = [](char c) -> unsigned
    {
        if (c >= '0' && c <= '9') return static_cast<unsigned>(c - '0');
        if (c >= 'A' && c <= 'F') return static_cast<unsigned>(c - 'A' + 10);
        return static_cast<unsigned>(c - 'a' + 10);
    };
    const unsigned declared = hex(sentence[length - 4]) * 16U + hex(sentence[length - 3]);
    if (declared != checksum)
        return NmeaParseResult::BadChecksum;
    for (size_t i = 1; i <= 5; ++i)
    {
        if (!ascii_upper(sentence[i]))
            return NmeaParseResult::Malformed;
    }
    if (sentence[6] != ',')
        return NmeaParseResult::Malformed;
    decoded.talker[0] = sentence[1];
    decoded.talker[1] = sentence[2];
    decoded.talker[2] = '\0';
    decoded.formatter[0] = sentence[3];
    decoded.formatter[1] = sentence[4];
    decoded.formatter[2] = sentence[5];
    decoded.formatter[3] = '\0';
    if (!is_gnss_talker(decoded.talker))
        return NmeaParseResult::IgnoredTalker;

    const char* fields[kMaxFields] = {};
    size_t lengths[kMaxFields] = {};
    int count = 0;
    size_t pos = 7;
    for (;;)
    {
        if (count >= kMaxFields)
            return NmeaParseResult::Malformed;
        const size_t start = pos;
        while (pos < star && sentence[pos] != ',')
            ++pos;
        fields[count] = sentence + start;
        lengths[count] = pos - start;
        ++count;
        if (pos >= star)
            break;
        ++pos;
    }

    decoded.kind = kind_from_formatter(decoded.formatter);
    if (decoded.kind == NmeaKind::RMC)
        decode_rmc(fields, lengths, count, decoded);
    else if (decoded.kind == NmeaKind::GGA)
        decode_gga(fields, lengths, count, decoded);
    else if (decoded.kind == NmeaKind::ZDA)
        decode_zda(fields, lengths, count, decoded);
    return NmeaParseResult::Ok;
}

const wchar_t* nmea_kind_name(NmeaKind kind) noexcept
{
    switch (kind)
    {
    case NmeaKind::RMC: return L"RMC";
    case NmeaKind::GGA: return L"GGA";
    case NmeaKind::ZDA: return L"ZDA";
    case NmeaKind::GLL: return L"GLL";
    case NmeaKind::VTG: return L"VTG";
    case NmeaKind::GSA: return L"GSA";
    case NmeaKind::GSV: return L"GSV";
    default: return L"other";
    }
}

const wchar_t* nmea_talker_name(const char* talker) noexcept
{
    if (talker == nullptr)
        return L"GNSS";
    if (std::strcmp(talker, "GN") == 0) return L"combined GNSS";
    if (std::strcmp(talker, "GP") == 0) return L"GPS";
    if (std::strcmp(talker, "GL") == 0) return L"GLONASS";
    if (std::strcmp(talker, "GA") == 0) return L"Galileo";
    if (std::strcmp(talker, "GB") == 0) return L"BeiDou";
    if (std::strcmp(talker, "GI") == 0) return L"NavIC";
    if (std::strcmp(talker, "GQ") == 0) return L"QZSS";
    return L"GNSS";
}

const wchar_t* nmea_quality_text(unsigned quality) noexcept
{
    switch (quality)
    {
    case 0: return L"invalid";
    case 1: return L"GPS SPS";
    case 2: return L"DGPS";
    case 3: return L"PPS";
    case 4: return L"RTK fixed";
    case 5: return L"Float RTK";
    case 6: return L"estimated DR";
    case 7: return L"manual input";
    case 8: return L"simulator";
    default: return L"unknown";
    }
}

const wchar_t* nmea_mode_text(char mode) noexcept
{
    switch (mode)
    {
    case 'A': return L"autonomous";
    case 'D': return L"differential";
    case 'E': return L"estimated DR";
    case 'F': return L"Float RTK";
    case 'M': return L"manual input";
    case 'N': return L"not valid";
    case 'P': return L"precise";
    case 'R': return L"RTK fixed";
    case 'S': return L"simulator";
    case 0: return L"not provided";
    default: return L"unknown";
    }
}

void NmeaAccumulator::reset() noexcept
{
    state = NmeaState{};
    std::memset(receipt_ring_, 0, sizeof(receipt_ring_));
    receipt_count_ = 0;
    receipt_next_ = 0;
    talker_activity_tick_ = 0;
}

void NmeaAccumulator::observe(const NmeaDecoded& decoded, uint64_t received_filetime,
                              uint64_t now_tick) noexcept
{
    state.streaming = true;
    state.last_sentence_tick = now_tick;
    ++state.accepted_sentences;
    const unsigned kind_index = static_cast<unsigned>(decoded.kind);
    if (kind_index < static_cast<unsigned>(NMEA_KIND_COUNT))
        ++state.kind_counts[kind_index];
    if ((decoded.kind == NmeaKind::RMC || decoded.kind == NmeaKind::GGA ||
         decoded.kind == NmeaKind::ZDA) && !decoded.data_valid)
        ++state.invalid_data;
    expire(now_tick);
    if (decoded.kind != NmeaKind::RMC && decoded.kind != NmeaKind::GGA)
        return;

    if (state.talker[0] == '\0')
    {
        // Only a usable sentence may select the feed. A leading void or
        // malformed-fix sentence must not lock out a valid talker for 3 seconds.
        if (!decoded.data_valid)
            return;
        state.talker[0] = decoded.talker[0];
        state.talker[1] = decoded.talker[1];
        state.talker[2] = '\0';
        talker_activity_tick_ = now_tick;
    }
    else if (state.talker[0] != decoded.talker[0] || state.talker[1] != decoded.talker[1])
    {
        const bool stale = talker_activity_tick_ == 0 ||
                           now_tick - talker_activity_tick_ > kTalkerFailoverMs;
        if (!stale || !decoded.data_valid)
            return;
        state.talker[0] = decoded.talker[0];
        state.talker[1] = decoded.talker[1];
        state.talker[2] = '\0';
        reset_talker_fields(state);
        receipt_count_ = 0;
        receipt_next_ = 0;
        talker_activity_tick_ = now_tick;
    }
    else if (decoded.data_valid)
    {
        talker_activity_tick_ = now_tick;
    }

    if (decoded.kind == NmeaKind::RMC)
    {
        state.rmc_seen = true;
        state.rmc_status = decoded.rmc_status;
        state.rmc_mode = decoded.rmc_mode;
        state.rmc_nav_status = decoded.rmc_nav_status;
        state.rmc_received_tick = now_tick;
        state.rmc_received_filetime = received_filetime;
        if (decoded.data_valid)
        {
            state.rmc_valid = true;
            state.rmc_utc_unix_ns = decoded.utc_unix_ns;
            const long double host_ns =
                static_cast<long double>(received_filetime - kUnixEpochFiletime) * 100.0L;
            const long double raw =
                (static_cast<long double>(decoded.utc_unix_ns) - host_ns) / 1000000.0L;
            if (std::isfinite(static_cast<double>(raw)))
            {
                const double offset_ms = static_cast<double>(raw);
                receipt_ring_[receipt_next_] = offset_ms;
                receipt_next_ = (receipt_next_ + 1) % NMEA_RECEIPT_WINDOW;
                if (receipt_count_ < NMEA_RECEIPT_WINDOW)
                    ++receipt_count_;
                state.receipt_samples = static_cast<unsigned>(receipt_count_);
                state.receipt_offset_ms = offset_ms;
                state.receipt_median_ms = median_of(receipt_ring_, receipt_count_);
            }
        }
        else
        {
            state.rmc_valid = false;
            state.rmc_utc_unix_ns = 0;
        }
    }
    else // GGA
    {
        state.gga_seen = true;
        state.gga_valid = decoded.data_valid;
        state.gga_quality = decoded.gga_quality;
        state.gga_satellites = decoded.gga_satellites;
        state.has_hdop = decoded.has_hdop;
        state.hdop = decoded.hdop;
        state.has_gga_position = decoded.has_position;
        state.latitude_deg = decoded.latitude_deg;
        state.longitude_deg = decoded.longitude_deg;
        state.has_gga_altitude = decoded.has_altitude;
        state.altitude_m = decoded.altitude_m;
        state.has_geoid_separation = decoded.has_geoid_separation;
        state.geoid_separation_m = decoded.geoid_separation_m;
        state.gga_time_of_day_ns = decoded.time.valid ? decoded.time.ns_of_day : 0;
        state.gga_received_filetime = received_filetime;
        state.gga_received_tick = now_tick;
    }

    state.gga_matches_rmc = false;
    if (state.rmc_valid && state.gga_valid)
    {
        int64_t of_day = state.rmc_utc_unix_ns % kNanosecondsPerDay;
        if (of_day < 0)
            of_day += kNanosecondsPerDay;
        state.gga_matches_rmc = of_day / kNanosecondsPerSecond ==
                                state.gga_time_of_day_ns / kNanosecondsPerSecond;
    }
}

void NmeaAccumulator::note_checksum_error(uint64_t now_tick) noexcept
{
    state.streaming = true;
    state.last_sentence_tick = now_tick;
    ++state.checksum_errors;
    expire(now_tick);
}

void NmeaAccumulator::note_malformed(uint64_t now_tick) noexcept
{
    state.streaming = true;
    state.last_sentence_tick = now_tick;
    ++state.malformed;
    expire(now_tick);
}

void NmeaAccumulator::note_ignored_talker(uint64_t now_tick) noexcept
{
    state.streaming = true;
    state.last_sentence_tick = now_tick;
    ++state.ignored_talkers;
    expire(now_tick);
}

bool NmeaAccumulator::expire(uint64_t now_tick) noexcept
{
    bool changed = false;
    if (state.rmc_valid &&
        (now_tick < state.rmc_received_tick ||
         now_tick - state.rmc_received_tick >= NMEA_STALE_AFTER_MS))
    {
        state.rmc_valid = false;
        state.rmc_utc_unix_ns = 0;
        changed = true;
    }
    if (state.gga_valid &&
        (now_tick < state.gga_received_tick ||
         now_tick - state.gga_received_tick >= NMEA_STALE_AFTER_MS))
    {
        state.gga_valid = false;
        changed = true;
    }
    bool matches = false;
    if (state.rmc_valid && state.gga_valid)
    {
        int64_t of_day = state.rmc_utc_unix_ns % kNanosecondsPerDay;
        if (of_day < 0)
            of_day += kNanosecondsPerDay;
        matches = of_day / kNanosecondsPerSecond ==
                  state.gga_time_of_day_ns / kNanosecondsPerSecond;
    }
    if (state.gga_matches_rmc != matches)
    {
        state.gga_matches_rmc = matches;
        changed = true;
    }
    return changed;
}

void NmeaAccumulator::go_idle() noexcept
{
    state.streaming = false;
    state.rmc_valid = false;
    state.gga_valid = false;
    state.gga_matches_rmc = false;
}

NmeaMonitor::~NmeaMonitor()
{
    stop();
}

bool NmeaMonitor::start(NmeaCallback callback, void* context) noexcept
{
    if (callback == nullptr || impl_ != nullptr)
        return false;
    auto* impl = new (std::nothrow) NmeaMonitorImpl();
    if (impl == nullptr)
        return false;
    impl->callback = callback;
    impl->context = context;
    impl->thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, nmea_monitor_thread, impl, 0, nullptr));
    if (impl->thread == nullptr)
    {
        delete impl;
        return false;
    }
    impl_ = impl;
    return true;
}

void NmeaMonitor::stop() noexcept
{
    if (impl_ == nullptr)
        return;
    auto* impl = static_cast<NmeaMonitorImpl*>(impl_);
    impl->stop.store(true, std::memory_order_release);
    if (impl->thread != nullptr)
    {
        WaitForSingleObject(impl->thread, INFINITE);
        CloseHandle(impl->thread);
        impl->thread = nullptr;
    }
    delete impl;
    impl_ = nullptr;
}

bool NmeaMonitor::is_running() const noexcept
{
    return impl_ != nullptr;
}
