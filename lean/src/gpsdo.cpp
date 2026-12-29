#include "gpsdo.h"
#include "ntp_core.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <setupapi.h>
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <process.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <new>
#include <vector>

namespace
{
constexpr uint16_t kLbeVendorId = 0x1dd2;
constexpr uint16_t kLbeMiniPid = 0x2211;
constexpr size_t kMaxUbxPayload = 1024;
constexpr size_t kUbxBufferSize = 4096;
constexpr DWORD kPulsePollMs = 200;
constexpr int64_t kGpsEpochUnixSeconds = 315964800; // 1980-01-06 00:00:00 UTC
constexpr int64_t kGpsUtcLeapSeconds = 18;           // in force since 2017-01-01

uint16_t read_le16(const uint8_t* p) noexcept
{
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                                 (static_cast<uint16_t>(p[1]) << 8));
}

uint32_t read_le32(const uint8_t* p) noexcept
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

int32_t read_le32_signed(const uint8_t* p) noexcept
{
    const uint32_t bits = read_le32(p);
    int32_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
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

bool is_leap_year(int year) noexcept
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

unsigned days_in_month(int year, unsigned month) noexcept
{
    static const unsigned days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12)
        return 0;
    return month == 2 && is_leap_year(year) ? 29U : days[month - 1];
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

bool utc_fields_to_ns(int year, unsigned month, unsigned day, unsigned hour,
                      unsigned minute, unsigned second, int32_t nano,
                      int64_t& result) noexcept
{
    if (year < 1980 || year > 2400 || month < 1 || month > 12 ||
        day < 1 || day > days_in_month(year, month) || hour > 23 || minute > 59 ||
        second > 60 || nano < -1000000000 || nano > 1000000000)
        return false;
    const int64_t days = days_from_civil(year, month, day);
    const int64_t seconds = days * 86400LL + static_cast<int64_t>(hour) * 3600LL +
                            static_cast<int64_t>(minute) * 60LL + static_cast<int64_t>(second);
    result = seconds * 1000000000LL + static_cast<int64_t>(nano);
    return true;
}

bool read_hid_string(HANDLE handle,
                     BOOLEAN (WINAPI* reader)(HANDLE, PVOID, ULONG),
                     wchar_t* destination, size_t capacity)
{
    if (destination == nullptr || capacity == 0)
        return false;
    wchar_t buffer[256] = {};
    if (reader == nullptr || !reader(handle, buffer, static_cast<ULONG>(sizeof(buffer))))
    {
        destination[0] = L'\0';
        return false;
    }
    set_text(destination, capacity, buffer);
    return true;
}

struct BulkBuffer
{
    uint8_t data[kUbxBufferSize] = {};
    size_t length = 0;

    void clear() noexcept { length = 0; }

    void append(const uint8_t* bytes, size_t count) noexcept
    {
        if (count == 0)
            return;
        if (count >= kUbxBufferSize)
        {
            std::memcpy(data, bytes + count - kUbxBufferSize, kUbxBufferSize);
            length = kUbxBufferSize;
            return;
        }
        if (length + count > kUbxBufferSize)
        {
            const size_t drop = length + count - kUbxBufferSize;
            std::memmove(data, data + drop, length - drop);
            length -= drop;
        }
        std::memcpy(data + length, bytes, count);
        length += count;
    }

    bool next(uint8_t& message_class, uint8_t& message_id,
              uint8_t* payload, size_t& payload_length) noexcept
    {
        for (;;)
        {
            size_t start = 0;
            while (start + 1 < length && !(data[start] == 0xB5 && data[start + 1] == 0x62))
                ++start;
            if (start + 1 == length && data[start] == 0xB5)
                break;
            if (start + 1 >= length)
            {
                length = 0;
                break;
            }
            if (start > 0)
            {
                std::memmove(data, data + start, length - start);
                length -= start;
            }
            if (length < 6)
                return false;
            const uint16_t declared = read_le16(data + 4);
            if (declared > kMaxUbxPayload)
            {
                std::memmove(data, data + 1, length - 1);
                --length;
                continue;
            }
            const size_t total = static_cast<size_t>(declared) + 8U;
            if (length < total)
                return false;
            uint8_t checksum_a = 0;
            uint8_t checksum_b = 0;
            for (size_t i = 2; i < total - 2; ++i)
            {
                checksum_a = static_cast<uint8_t>(checksum_a + data[i]);
                checksum_b = static_cast<uint8_t>(checksum_b + checksum_a);
            }
            if (checksum_a != data[total - 2] || checksum_b != data[total - 1])
            {
                std::memmove(data, data + 1, length - 1);
                --length;
                continue;
            }
            message_class = data[2];
            message_id = data[3];
            payload_length = declared;
            if (payload != nullptr && declared > 0)
                std::memcpy(payload, data + 6, declared);
            std::memmove(data, data + total, length - total);
            length -= total;
            return true;
        }
        return false;
    }
};

bool find_lbe_path(wchar_t* path, size_t path_capacity,
                   wchar_t* serial, size_t serial_capacity) noexcept
{
    if (path == nullptr || path_capacity == 0)
        return false;
    path[0] = L'\0';
    if (serial != nullptr && serial_capacity > 0)
        serial[0] = L'\0';
    GUID hid_guid{};
    HidD_GetHidGuid(&hid_guid);
    HDEVINFO devices = SetupDiGetClassDevsW(&hid_guid, nullptr, nullptr,
                                            DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devices == INVALID_HANDLE_VALUE)
        return false;
    bool found = false;
    for (DWORD index = 0; index < 256 && !found; ++index)
    {
        SP_DEVICE_INTERFACE_DATA interface_data{};
        interface_data.cbSize = sizeof(interface_data);
        if (!SetupDiEnumDeviceInterfaces(devices, nullptr, &hid_guid, index, &interface_data))
            break;
        DWORD needed = 0;
        SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, nullptr, 0, &needed, nullptr);
        if (needed == 0)
            continue;
        std::vector<unsigned char> storage(needed);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(storage.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        SP_DEVINFO_DATA device_info{};
        device_info.cbSize = sizeof(device_info);
        if (!SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, detail, needed, nullptr, &device_info))
            continue;
        HANDLE probe = CreateFileW(detail->DevicePath, 0,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                   OPEN_EXISTING, 0, nullptr);
        if (probe == INVALID_HANDLE_VALUE)
            continue;
        HIDD_ATTRIBUTES attributes{};
        attributes.Size = sizeof(attributes);
        const bool match = HidD_GetAttributes(probe, &attributes) != FALSE &&
                           attributes.VendorID == kLbeVendorId && attributes.ProductID == kLbeMiniPid;
        CloseHandle(probe);
        if (match && std::wcslen(detail->DevicePath) < path_capacity)
        {
            std::wcscpy(path, detail->DevicePath);
            if (serial != nullptr && serial_capacity > 0)
            {
                // The HID interface is a generated child instance such as
                // "a&d96584a&0&0000". Firmware v1.20 makes it a composite
                // device, so the printed USB serial (ACBF7D2241) is two parent
                // levels up, on the USB\VID_1DD2&PID_2211\<serial> instance.
                // Walk parents rather than trusting one level or a HID string
                // descriptor that can fail while a UBX stream is active.
                DEVINST ancestor = device_info.DevInst;
                for (int depth = 0; depth < 5; ++depth)
                {
                    wchar_t instance_id[512] = {};
                    if (CM_Get_Device_IDW(ancestor, instance_id, 512, 0) != CR_SUCCESS)
                        break;
                    if (std::wcsncmp(instance_id, L"USB\\", 4) == 0 &&
                        std::wcsstr(instance_id, L"VID_1DD2&PID_2211") != nullptr &&
                        std::wcsstr(instance_id, L"&MI_") == nullptr)
                    {
                        const wchar_t* slash = std::wcsrchr(instance_id, L'\\');
                        if (slash != nullptr && slash[1] != L'\0')
                        {
                            set_text(serial, serial_capacity, slash + 1);
                            break;
                        }
                    }
                    DEVINST parent = 0;
                    if (CM_Get_Parent(&parent, ancestor, 0) != CR_SUCCESS)
                        break;
                    ancestor = parent;
                }
            }
            found = true;
        }
    }
    SetupDiDestroyDeviceInfoList(devices);
    return found;
}

// Feature-report helpers shared by the monitor session and the device
// configuration API. HidD_GetFeature returns report ID 0 followed by the
// 60-byte report; HidD_SetFeature sends report ID 0, the opcode in byte 1
// and the payload from byte 2. Both try the descriptor length plus the
// common fallback lengths because some firmware revisions disagree about
// the report size.
bool hid_get_feature_any(HANDLE control, uint16_t feature_report_length,
                         uint8_t* buffer, size_t capacity, DWORD* returned_length) noexcept
{
    if (control == INVALID_HANDLE_VALUE || buffer == nullptr || capacity < 72)
        return false;
    const DWORD candidates[] = {
        feature_report_length, 61, 64, 65, 66, static_cast<DWORD>(feature_report_length) + 3U
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); ++i)
    {
        const DWORD candidate = candidates[i];
        if (candidate < 2 || candidate > capacity)
            continue;
        bool duplicate = false;
        for (size_t j = 0; j < i; ++j)
        {
            if (candidates[j] == candidate)
            {
                duplicate = true;
                break;
            }
        }
        if (duplicate)
            continue;
        std::memset(buffer, 0, capacity);
        if (HidD_GetFeature(control, buffer, candidate))
        {
            if (returned_length != nullptr)
                *returned_length = candidate;
            return true;
        }
    }
    return false;
}

bool hid_send_command(HANDLE control, uint16_t feature_report_length,
                      uint8_t opcode, const uint8_t* payload, size_t payload_length) noexcept
{
    if (control == INVALID_HANDLE_VALUE)
        return false;
    uint8_t report[128] = {};
    report[0] = 0; // report ID (unnumbered device)
    report[1] = opcode;
    const size_t room = sizeof(report) - 2;
    if (payload != nullptr && payload_length > 0)
        std::memcpy(report + 2, payload, std::min(payload_length, room));
    const DWORD lengths[] = { feature_report_length, 61, 64, 65, 66 };
    for (size_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); ++i)
    {
        bool duplicate = false;
        for (size_t j = 0; j < i; ++j)
        {
            if (lengths[j] == lengths[i])
            {
                duplicate = true;
                break;
            }
        }
        if (duplicate || lengths[i] < 2 || lengths[i] > sizeof(report))
            continue;
        if (HidD_SetFeature(control, report, lengths[i]))
            return true;
    }
    return false;
}

struct DeviceSession
{
    HANDLE control = INVALID_HANDLE_VALUE;
    HANDLE input = INVALID_HANDLE_VALUE;
    HANDLE input_event = nullptr;
    uint16_t input_report_length = 0;
    uint16_t feature_report_length = 0;
    uint8_t read_buffer[128] = {};
    DWORD read_length = 0;
    DWORD last_error = 0;
    GpsDoState state;
    BulkBuffer ubx;
    uint64_t next_pulse_poll = 0;

    ~DeviceSession() { close(); }
    DeviceSession() = default;
    DeviceSession(const DeviceSession&) = delete;
    DeviceSession& operator=(const DeviceSession&) = delete;

    void close() noexcept
    {
        if (input != INVALID_HANDLE_VALUE)
        {
            CloseHandle(input);
            input = INVALID_HANDLE_VALUE;
        }
        if (input_event != nullptr)
        {
            CloseHandle(input_event);
            input_event = nullptr;
        }
        if (control != INVALID_HANDLE_VALUE)
        {
            CloseHandle(control);
            control = INVALID_HANDLE_VALUE;
        }
    }

    bool get_feature_any(uint8_t* buffer, size_t capacity, DWORD* returned_length) noexcept
    {
        return hid_get_feature_any(control, feature_report_length, buffer, capacity, returned_length);
    }

    bool send_command(uint8_t opcode, const uint8_t* payload, size_t payload_length) noexcept
    {
        return hid_send_command(control, feature_report_length, opcode, payload, payload_length);
    }

    bool decode_output_config(const uint8_t* feature_buffer) noexcept
    {
        // HidD_GetFeature returns report ID 0 followed by the 60-byte report.
        const uint8_t* data = feature_buffer + 1;
        const uint32_t fin = static_cast<uint32_t>(data[2]) |
                             (static_cast<uint32_t>(data[3]) << 8) |
                             (static_cast<uint32_t>(data[4]) << 16);
        const uint32_t n3 = (static_cast<uint32_t>(data[5]) |
                            (static_cast<uint32_t>(data[6]) << 8) |
                            (static_cast<uint32_t>(data[7]) << 16)) + 1U;
        const uint32_t n2hs = static_cast<uint32_t>(data[8]) + 4U;
        const uint32_t n2ls = (static_cast<uint32_t>(data[9]) |
                              (static_cast<uint32_t>(data[10]) << 8) |
                              (static_cast<uint32_t>(data[11]) << 16)) + 1U;
        const uint32_t n1hs = static_cast<uint32_t>(data[12]) + 4U;
        const uint32_t nc1 = (static_cast<uint32_t>(data[13]) |
                             (static_cast<uint32_t>(data[14]) << 8) |
                             (static_cast<uint32_t>(data[15]) << 16)) + 1U;
        const uint64_t denominator = static_cast<uint64_t>(n3) * n1hs * nc1;
        state.output_hz = denominator != 0
            ? static_cast<uint32_t>((static_cast<uint64_t>(fin) * n2hs * n2ls) / denominator)
            : 0U;
        state.output_enabled = data[0] != 0;
        state.drive_ma = static_cast<uint8_t>(((data[1] & 0x03U) + 1U) * 8U);
        return state.output_hz != 0;
    }

    bool enable_gps_stream() noexcept
    {
        const uint8_t refresh = 0x04;
        if (!send_command(0x0A, &refresh, 1))
            return false;
        Sleep(20);
        for (int i = 0; i < 2; ++i)
        {
            uint8_t ignored[128] = {};
            DWORD ignored_length = 0;
            get_feature_any(ignored, sizeof(ignored), &ignored_length);
            Sleep(20);
        }
        const uint8_t nav_sat[]   = {0x06, 0x01, 0x08, 0x00, 0x01, 0x35, 0x14};
        const uint8_t nav_clock[] = {0x06, 0x01, 0x08, 0x00, 0x01, 0x22, 0x14};
        const uint8_t nav_pvt[]   = {0x06, 0x01, 0x08, 0x00, 0x01, 0x07, 0x0A};
        const uint8_t* messages[] = { nav_sat, nav_clock, nav_pvt };
        for (const uint8_t* message : messages)
        {
            if (!send_command(0x08, message, 7))
                return false;
            Sleep(15);
        }
        return true;
    }

    bool poll_time_pulse() noexcept
    {
        const uint8_t poll[] = {0x0D, 0x01, 0x00, 0x00};
        return send_command(0x08, poll, sizeof(poll));
    }

    bool open(wchar_t* error, size_t error_capacity) noexcept
    {
        close();
        state = GpsDoState{};
        ubx.clear();
        last_error = 0;
        wchar_t path[512] = {};
        wchar_t fallback_serial[40] = {};
        if (!find_lbe_path(path, 512, fallback_serial, 40))
        {
            std::swprintf(error, error_capacity, L"Leo Bodnar Mini GPSDO not found on USB.");
            return false;
        }
        control = CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, 0, nullptr);
        if (control == INVALID_HANDLE_VALUE)
        {
            last_error = GetLastError();
            std::swprintf(error, error_capacity, L"Could not open the GPSDO HID interface (Windows error %lu).",
                          static_cast<unsigned long>(last_error));
            close();
            return false;
        }

        read_hid_string(control, HidD_GetProductString, state.product, 80);
        read_hid_string(control, HidD_GetManufacturerString, state.manufacturer, 64);
        read_hid_string(control, HidD_GetSerialNumberString, state.serial, 40);
        // These string descriptors can fail while a previous UBX stream is still
        // active. Fall back to the product identity and the USB instance serial.
        if (state.product[0] == L'\0')
            set_text(state.product, 80, L"mini GPS Reference Clock");
        if (state.manufacturer[0] == L'\0')
            set_text(state.manufacturer, 64, L"Leo Bodnar Electronics");
        // A composite-device firmware can expose a generated interface name
        // (for example "A&D96584A&0&0000") in place of the printed serial.
        // Never use that unstable name as the calibration key when the USB
        // ancestor supplied the genuine serial.
        if (fallback_serial[0] != L'\0' &&
            (state.serial[0] == L'\0' || std::wcschr(state.serial, L'&') != nullptr))
            set_text(state.serial, 40, fallback_serial);
        HIDD_ATTRIBUTES attributes{};
        attributes.Size = sizeof(attributes);
        if (HidD_GetAttributes(control, &attributes))
            state.firmware_raw = attributes.VersionNumber;

        PHIDP_PREPARSED_DATA preparsed = nullptr;
        if (!HidD_GetPreparsedData(control, &preparsed) || preparsed == nullptr)
        {
            last_error = GetLastError();
            std::swprintf(error, error_capacity, L"Could not read the GPSDO HID report descriptor.");
            close();
            return false;
        }
        HIDP_CAPS caps{};
        const NTSTATUS caps_status = HidP_GetCaps(preparsed, &caps);
        HidD_FreePreparsedData(preparsed);
        if (caps_status != HIDP_STATUS_SUCCESS || caps.InputReportByteLength < 3 ||
            caps.FeatureReportByteLength < 21)
        {
            std::swprintf(error, error_capacity, L"Unexpected GPSDO HID report layout.");
            close();
            return false;
        }
        input_report_length = caps.InputReportByteLength;
        feature_report_length = caps.FeatureReportByteLength;
        if (input_report_length > sizeof(read_buffer))
        {
            std::swprintf(error, error_capacity, L"GPSDO HID input report is too large.");
            close();
            return false;
        }

        uint8_t feature[128] = {};
        DWORD feature_length = 0;
        if (get_feature_any(feature, sizeof(feature), &feature_length))
            decode_output_config(feature);

        input_event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (input_event == nullptr)
        {
            last_error = GetLastError();
            std::swprintf(error, error_capacity, L"Could not create the GPSDO input event.");
            close();
            return false;
        }
        input = CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (input == INVALID_HANDLE_VALUE)
        {
            last_error = GetLastError();
            std::swprintf(error, error_capacity, L"Could not open the GPSDO input stream (Windows error %lu).",
                          static_cast<unsigned long>(last_error));
            close();
            return false;
        }
        if (!enable_gps_stream())
        {
            last_error = GetLastError();
            std::swprintf(error, error_capacity, L"The GPSDO did not accept the UBX time-stream setup.");
            close();
            return false;
        }
        state.connected = true;
        state.streaming = true;
        state.message[0] = L'\0';

        // Prime the lock state from the first status report before announcing
        // the connection, so callers do not briefly see a false UNLOCKED state.
        for (int attempt = 0; attempt < 10; ++attempt)
        {
            const int received = read_report(50);
            if (received > 0)
            {
                unsigned ignored_events = 0;
                process_report(ignored_events);
                break;
            }
            if (received < 0)
                break;
        }
        next_pulse_poll = GetTickCount64();
        return true;
    }

    int read_report(DWORD timeout_ms) noexcept
    {
        if (input == INVALID_HANDLE_VALUE || input_event == nullptr)
            return -1;
        ResetEvent(input_event);
        OVERLAPPED overlapped{};
        overlapped.hEvent = input_event;
        DWORD bytes = 0;
        read_length = 0;
        const BOOL started = ReadFile(input, read_buffer, input_report_length, &bytes, &overlapped);
        if (!started)
        {
            const DWORD start_error = GetLastError();
            if (start_error != ERROR_IO_PENDING)
            {
                last_error = start_error;
                return -1;
            }
            const DWORD wait_result = WaitForSingleObject(input_event, timeout_ms);
            if (wait_result == WAIT_TIMEOUT)
            {
                CancelIoEx(input, &overlapped);
                DWORD ignored = 0;
                GetOverlappedResult(input, &overlapped, &ignored, TRUE);
                return 0;
            }
            if (wait_result != WAIT_OBJECT_0)
            {
                last_error = GetLastError();
                CancelIoEx(input, &overlapped);
                DWORD ignored = 0;
                GetOverlappedResult(input, &overlapped, &ignored, TRUE);
                return -1;
            }
            if (!GetOverlappedResult(input, &overlapped, &bytes, FALSE))
            {
                last_error = GetLastError();
                return -1;
            }
        }
        if (bytes > sizeof(read_buffer))
            bytes = sizeof(read_buffer);
        read_length = bytes;
        return static_cast<int>(bytes);
    }

    unsigned handle_ubx(uint8_t message_class, uint8_t message_id,
                        const uint8_t* payload, size_t length) noexcept
    {
        if (message_class == 0x01 && message_id == 0x07 && length >= 92)
        {
            const int year = read_le16(payload + 4);
            const unsigned month = payload[6];
            const unsigned day = payload[7];
            const unsigned hour = payload[8];
            const unsigned minute = payload[9];
            const unsigned second = payload[10];
            const uint8_t valid = payload[11];
            const int32_t nano = read_le32_signed(payload + 16);
            const uint8_t fix_type = payload[20];
            const uint8_t flags = payload[21];
            const uint8_t satellites = payload[23];
            int64_t utc_ns = 0;
            const bool fields_ok = utc_fields_to_ns(year, month, day, hour, minute, second,
                                                    nano, utc_ns);
            state.fix_type = fix_type;
            state.satellites = satellites;
            state.fix_ok = fix_type >= 2 && (flags & 0x01U) != 0;
            state.time_acc_ns = read_le32(payload + 12);
            state.utc_valid = (valid & 0x03U) == 0x03U && fields_ok;
            state.utc_unix_ns = state.utc_valid ? utc_ns : 0;
            state.longitude_deg = static_cast<double>(read_le32_signed(payload + 24)) * 1e-7;
            state.latitude_deg = static_cast<double>(read_le32_signed(payload + 28)) * 1e-7;
            state.altitude_m = static_cast<double>(read_le32_signed(payload + 36)) / 1000.0;
            state.h_acc_m = static_cast<double>(read_le32(payload + 40)) / 1000.0;
            state.v_acc_m = static_cast<double>(read_le32(payload + 44)) / 1000.0;
            state.speed_mps = static_cast<double>(read_le32(payload + 60)) / 1000.0;
            state.heading_deg = static_cast<double>(read_le32_signed(payload + 64)) * 1e-5;
            state.speed_acc_mps = static_cast<double>(read_le32(payload + 68)) / 1000.0;
            const uint16_t pdop_raw = read_le16(payload + 76);
            state.pdop = pdop_raw == 0xffffU ? 0.0 : static_cast<double>(pdop_raw) * 0.01;
            return GPSDO_EVENT_PVT;
        }
        if (message_class == 0x01 && message_id == 0x22 && length >= 20)
        {
            const bool first = !state.has_clock;
            state.has_clock = true;
            state.clock_bias_ns = read_le32_signed(payload + 4);
            state.clock_drift_nsps = read_le32_signed(payload + 8);
            state.clock_time_acc_ns = read_le32(payload + 12);
            state.clock_freq_acc_psps = read_le32(payload + 16);
            return first ? GPSDO_EVENT_STATUS : 0U;
        }
        if (message_class == 0x01 && message_id == 0x35 && length >= 8)
        {
            const unsigned reported = payload[5];
            unsigned available = static_cast<unsigned>((length - 8) / 12);
            if (available > reported)
                available = reported;
            if (available > GPSDO_MAX_SATELLITES)
                available = GPSDO_MAX_SATELLITES;
            state.satellites_in_view = reported;
            state.satellite_count = available;
            state.satellites_tracked = 0;
            state.satellites_used = 0;
            for (unsigned i = 0; i < available; ++i)
            {
                const uint8_t* entry = payload + 8 + i * 12;
                GpsDoSatellite& satellite = state.satellite_list[i];
                satellite = GpsDoSatellite{};
                satellite.gnss_id = entry[0];
                satellite.sv_id = entry[1];
                satellite.cno = entry[2];
                satellite.elevation_deg = static_cast<int8_t>(entry[3]);
                satellite.azimuth_deg = static_cast<int16_t>(read_le16(entry + 4));
                const uint32_t sat_flags = read_le32(entry + 8);
                satellite.used = (sat_flags & 0x08U) != 0;
                if (satellite.cno > 0)
                    ++state.satellites_tracked;
                if (satellite.used)
                    ++state.satellites_used;
            }
            return GPSDO_EVENT_SAT;
        }
        if (message_class == 0x0D && message_id == 0x01 && length >= 16)
        {
            GpsDoTimePulse pulse;
            if (!gpsdo_parse_timtp(payload, length, pulse))
                return 0U;
            pulse.received_filetime = ntp_now_utc_filetime();
            state.pulse = pulse;
            return GPSDO_EVENT_PULSE;
        }
        return 0U;
    }

    unsigned process_report(unsigned& events) noexcept
    {
        if (read_length < 2)
            return 0U;
        const uint8_t* data = read_buffer;
        size_t length = read_length;
        if (read_length == input_report_length && data[0] == 0)
        {
            ++data;
            --length;
        }
        if (length < 2)
            return 0U;
        const uint8_t loss = data[0];
        const uint8_t status = data[1];
        const bool pll_locked = (status & 0x02U) == 0;
        const bool gps_locked = (status & 0x01U) == 0;
        if (state.signal_loss != loss || state.pll_locked != pll_locked ||
            state.gps_locked != gps_locked)
        {
            state.signal_loss = loss;
            state.pll_locked = pll_locked;
            state.gps_locked = gps_locked;
            events |= GPSDO_EVENT_STATUS;
        }
        if ((status & 0x80U) == 0 || length <= 2)
            return 0U;
        ubx.append(data + 2, length - 2);
        uint8_t message_class = 0;
        uint8_t message_id = 0;
        uint8_t payload[kMaxUbxPayload] = {};
        size_t payload_length = 0;
        while (ubx.next(message_class, message_id, payload, payload_length))
            events |= handle_ubx(message_class, message_id, payload, payload_length);
        return 0U;
    }
};

struct GpsDoMonitorImpl
{
    std::atomic<bool> stop{false};
    HANDLE thread = nullptr;
    GpsDoCallback callback = nullptr;
    void* context = nullptr;
};

void wait_interruptible(const std::atomic<bool>& stop, unsigned milliseconds) noexcept
{
    for (unsigned waited = 0; waited < milliseconds; )
    {
        if (stop.load(std::memory_order_acquire))
            break;
        const unsigned slice = std::min(50U, milliseconds - waited);
        Sleep(slice);
        waited += slice;
    }
}

unsigned __stdcall gpsdo_monitor_thread(void* parameter)
{
    GpsDoMonitorImpl* impl = static_cast<GpsDoMonitorImpl*>(parameter);
    bool missing_reported = false;
    while (!impl->stop.load(std::memory_order_acquire))
    {
        DeviceSession session;
        wchar_t error[160] = {};
        if (!session.open(error, 160))
        {
            if (!missing_reported)
            {
                GpsDoState state;
                state.connected = false;
                set_text(state.message, 160, error);
                impl->callback(impl->context, state, GPSDO_EVENT_DISCONNECTED);
                missing_reported = true;
            }
            wait_interruptible(impl->stop, 1500);
            continue;
        }
        missing_reported = false;
        impl->callback(impl->context, session.state, GPSDO_EVENT_CONNECTED);
        ULONGLONG next_poll = GetTickCount64();
        wchar_t lost_error[160] = {};
        bool lost = false;
        while (!impl->stop.load(std::memory_order_acquire))
        {
            const ULONGLONG now = GetTickCount64();
            if (now >= next_poll)
            {
                session.poll_time_pulse();
                next_poll = now + kPulsePollMs;
            }
            const int received = session.read_report(50);
            if (received < 0)
            {
                lost = true;
                std::swprintf(lost_error, 160, L"GPSDO USB read failed (Windows error %lu).",
                              static_cast<unsigned long>(session.last_error));
                break;
            }
            if (received == 0)
                continue;
            unsigned events = 0;
            session.process_report(events);
            if (events != 0)
                impl->callback(impl->context, session.state, events);
        }
        session.close();
        if (!impl->stop.load(std::memory_order_acquire) && lost)
        {
            GpsDoState state;
            state.connected = false;
            set_text(state.message, 160, lost_error);
            impl->callback(impl->context, state, GPSDO_EVENT_DISCONNECTED);
            missing_reported = true;
            wait_interruptible(impl->stop, 1500);
        }
    }
    return 0;
}

} // namespace

const wchar_t* gpsdo_fix_text(uint8_t fix_type) noexcept
{
    switch (fix_type)
    {
    case 0: return L"no fix";
    case 1: return L"dead reckoning";
    case 2: return L"2D fix";
    case 3: return L"3D fix";
    case 4: return L"GNSS+DR fix";
    case 5: return L"time-only fix";
    default: return L"unknown fix";
    }
}

double gpsdo_median_pulse_offset(const double* samples, int count) noexcept
{
    if (samples == nullptr || count <= 0)
        return 0.0;
    if (count > GPSDO_MAX_PULSE_WINDOW)
        count = GPSDO_MAX_PULSE_WINDOW;
    double sorted[GPSDO_MAX_PULSE_WINDOW] = {};
    std::memcpy(sorted, samples, static_cast<size_t>(count) * sizeof(double));
    std::sort(sorted, sorted + count);
    const int middle = count / 2;
    if ((count & 1) != 0)
        return sorted[middle];
    return 0.5 * (sorted[middle - 1] + sorted[middle]);
}

bool gpsdo_parse_timtp(const uint8_t* payload, size_t length, GpsDoTimePulse& pulse) noexcept
{
    pulse = GpsDoTimePulse{};
    if (payload == nullptr || length < 16)
        return false;
    pulse.valid = true;
    pulse.tow_ms = read_le32(payload + 0);
    pulse.sub_ms = read_le32(payload + 4);
    pulse.qerr_ps = read_le32_signed(payload + 8);
    pulse.week = read_le16(payload + 12);
    const uint8_t flags = payload[14];
    pulse.time_base_utc = (flags & 0x01U) != 0;
    pulse.utc_available = (flags & 0x02U) != 0;
    pulse.raim_active = ((flags >> 2) & 0x03U) == 2U;
    pulse.qerr_valid = (flags & 0x10U) == 0;
    pulse.utc_valid = pulse.utc_available;
    if (!pulse.utc_valid)
        return true;
    if (pulse.tow_ms >= 7U * 24U * 60U * 60U * 1000U)
    {
        pulse.utc_valid = false;
        return true;
    }
    long double seconds = static_cast<long double>(kGpsEpochUnixSeconds) +
                          static_cast<long double>(pulse.week) * 604800.0L +
                          static_cast<long double>(pulse.tow_ms) / 1000.0L +
                          (static_cast<long double>(pulse.sub_ms) / 4294967296.0L) / 1000.0L;
    if (!pulse.time_base_utc)
        seconds -= static_cast<long double>(kGpsUtcLeapSeconds);
    pulse.utc_unix_ns = static_cast<int64_t>(std::llround(seconds * 1000000000.0L));
    return true;
}

GpsDoMonitor::~GpsDoMonitor()
{
    stop();
}

bool GpsDoMonitor::start(GpsDoCallback callback, void* context) noexcept
{
    if (callback == nullptr || impl_ != nullptr)
        return false;
    auto* impl = new (std::nothrow) GpsDoMonitorImpl();
    if (impl == nullptr)
        return false;
    impl->callback = callback;
    impl->context = context;
    impl->thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, gpsdo_monitor_thread, impl, 0, nullptr));
    if (impl->thread == nullptr)
    {
        delete impl;
        return false;
    }
    impl_ = impl;
    return true;
}

void GpsDoMonitor::stop() noexcept
{
    if (impl_ == nullptr)
        return;
    auto* impl = static_cast<GpsDoMonitorImpl*>(impl_);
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

bool GpsDoMonitor::is_running() const noexcept
{
    return impl_ != nullptr;
}

// ---- Device configuration API ----

namespace
{
// Minimal control-handle session used only for configuration reads and
// writes. Independent of the monitor's DeviceSession so the settings dialog
// can access the device while the monitor keeps streaming; the HID
// interface is opened with sharing, so both handles coexist.
struct ConfigSession
{
    HANDLE control = INVALID_HANDLE_VALUE;
    uint16_t feature_report_length = 0;

    ConfigSession() = default;
    ConfigSession(const ConfigSession&) = delete;
    ConfigSession& operator=(const ConfigSession&) = delete;
    ~ConfigSession() { close(); }

    void close() noexcept
    {
        if (control != INVALID_HANDLE_VALUE)
        {
            CloseHandle(control);
            control = INVALID_HANDLE_VALUE;
        }
    }

    bool open(wchar_t* error, size_t error_capacity) noexcept
    {
        wchar_t path[512] = {};
        wchar_t fallback_serial[40] = {};
        if (!find_lbe_path(path, 512, fallback_serial, 40))
        {
            set_text(error, error_capacity, L"Leo Bodnar Mini GPSDO not found on USB.");
            return false;
        }
        control = CreateFileW(path, GENERIC_READ | GENERIC_WRITE,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, 0, nullptr);
        if (control == INVALID_HANDLE_VALUE)
        {
            const DWORD err = GetLastError();
            std::swprintf(error, error_capacity,
                          L"Could not open the GPSDO HID interface (Windows error %lu). "
                          L"Close other programs using the clock and retry.",
                          static_cast<unsigned long>(err));
            close();
            return false;
        }
        PHIDP_PREPARSED_DATA preparsed = nullptr;
        if (!HidD_GetPreparsedData(control, &preparsed) || preparsed == nullptr)
        {
            set_text(error, error_capacity, L"Could not read the GPSDO HID report descriptor.");
            close();
            return false;
        }
        HIDP_CAPS caps{};
        const NTSTATUS caps_status = HidP_GetCaps(preparsed, &caps);
        HidD_FreePreparsedData(preparsed);
        if (caps_status != HIDP_STATUS_SUCCESS || caps.FeatureReportByteLength < 21)
        {
            set_text(error, error_capacity, L"Unexpected GPSDO HID report layout.");
            close();
            return false;
        }
        feature_report_length = caps.FeatureReportByteLength;
        return true;
    }

    bool read_config(GpsDoDeviceConfig& config, wchar_t* error, size_t error_capacity) noexcept
    {
        // This device intermittently answers ERROR_GEN_FAILURE while busy;
        // retry each configuration request a few times before giving up.
        uint8_t feature[128] = {};
        DWORD feature_length = 0;
        bool have_feature = false;
        for (int attempt = 0; attempt < 5 && !have_feature; ++attempt)
        {
            if (attempt > 0)
                Sleep(25);
            have_feature = hid_get_feature_any(control, feature_report_length,
                                               feature, sizeof(feature), &feature_length);
        }
        if (!have_feature)
        {
            set_text(error, error_capacity,
                     L"The GPSDO did not return its configuration report (repeatedly busy or unplugged).");
            return false;
        }
        if (!gpsdo_decode_config_image(feature, feature_length, config))
        {
            set_text(error, error_capacity, L"The GPSDO configuration report has an unexpected layout.");
            return false;
        }
        wchar_t serial[40] = {};
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            if (read_hid_string(control, HidD_GetSerialNumberString, serial, 40))
                break;
            if (attempt < 2)
                Sleep(25);
        }
        if (serial[0] != L'\0')
            set_text(config.serial, 40, serial);
        HIDD_ATTRIBUTES attributes{};
        attributes.Size = sizeof(attributes);
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            if (HidD_GetAttributes(control, &attributes))
                break;
            if (attempt < 2)
                Sleep(25);
        }
        config.firmware_raw = attributes.VersionNumber;
        return true;
    }
};

uint32_t config_le24(const uint8_t* p) noexcept
{
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16);
}

void config_put_le24(uint8_t* p, uint32_t value) noexcept
{
    p[0] = static_cast<uint8_t>(value & 0xFFU);
    p[1] = static_cast<uint8_t>((value >> 8) & 0xFFU);
    p[2] = static_cast<uint8_t>((value >> 16) & 0xFFU);
}

bool config_lower_divider_valid(uint32_t value, bool allow_one) noexcept
{
    if (value == 1U)
        return allow_one;
    return value >= 2U && value <= (1U << 20) && (value & 1U) == 0U;
}

bool config_pll_differ(const GpsDoDeviceConfig& a, const GpsDoDeviceConfig& b) noexcept
{
    return a.fin_hz != b.fin_hz || a.n3 != b.n3 || a.n2_hs != b.n2_hs ||
           a.n2_ls != b.n2_ls || a.n1_hs != b.n1_hs || a.nc1_ls != b.nc1_ls ||
           a.nc2_ls != b.nc2_ls || a.skew != b.skew || a.bw != b.bw;
}

bool config_timecode_differ(const GpsDoDeviceConfig& a, const GpsDoDeviceConfig& b) noexcept
{
    return a.timecode_enabled != b.timecode_enabled ||
           a.timecode_framerate != b.timecode_framerate ||
           a.timezone_quarters != b.timezone_quarters;
}

// The timecode write command is not identified yet: the vendor app changes
// the timecode fields immediately on checkbox/combo events, but its exact
// feature report for them has not been captured, and blind opcode probing
// stopped the device's USB once (opcode 6 resets the USB link on this
// family). Until the command is verified, timecode changes are rejected.
constexpr bool kTimecodeWriteSupported = false;

// SetFeature on this device intermittently fails while the firmware is
// busy; retry a few times before reporting a rejection. The payloads are
// absolute values, so a repeated command is idempotent.
bool config_send_command_retry(ConfigSession& session, uint8_t opcode,
                               const uint8_t* payload, size_t payload_length) noexcept
{
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        if (hid_send_command(session.control, session.feature_report_length,
                             opcode, payload, payload_length))
            return true;
        if (attempt < 2)
            Sleep(25);
    }
    return false;
}

} // namespace

GpsDoPllSolution gpsdo_solve_pll(uint32_t fin_hz, uint32_t target_hz) noexcept
{
    GpsDoPllSolution solution;
    if (fin_hz < 10000U || fin_hz > 16000000U)
        return solution;
    if (target_hz < 450U || target_hz > 808000000U)
        return solution;

    uint64_t a = target_hz;
    uint64_t b = fin_hz;
    while (b != 0)
    {
        const uint64_t t = b;
        b = a % b;
        a = t;
    }
    const uint64_t p = static_cast<uint64_t>(target_hz) / a; // target / gcd
    const uint64_t q = static_cast<uint64_t>(fin_hz) / a;    // fin / gcd

    // Two passes, matching the behaviour captured from the vendor tool and
    // the bvernoux/lbe-142x Mini support: prefer a VCO frequency in the
    // 5..6.5 GHz band seen on the wire; if no exact divider fit exists
    // there, accept any valid solution.
    for (int pass = 0; pass < 2 && !solution.found; ++pass)
    {
        for (uint64_t k = 1; k <= 4096; ++k)
        {
            const uint64_t m = k * p; // n2_hs * n2_ls (n3 = 1)
            const uint64_t d = k * q; // n1_hs * nc1_ls
            if (m > 11ULL * (1ULL << 20))
                break;
            const uint64_t fosc = static_cast<uint64_t>(fin_hz) * m;
            if (pass == 0 && (fosc < 5000000000ULL || fosc > 6500000000ULL))
                continue;
            for (uint32_t n2hs = 11; n2hs >= 4; --n2hs)
            {
                if (m % n2hs != 0)
                    continue;
                const uint64_t n2ls = m / n2hs;
                if (n2ls > (1ULL << 20) || !config_lower_divider_valid(static_cast<uint32_t>(n2ls), false))
                    continue;
                for (uint32_t n1hs = 11; n1hs >= 4; --n1hs)
                {
                    if (d % n1hs != 0)
                        continue;
                    const uint64_t nc1 = d / n1hs;
                    if (nc1 > (1ULL << 20) || !config_lower_divider_valid(static_cast<uint32_t>(nc1), true))
                        continue;
                    solution.found = true;
                    solution.fin_hz = fin_hz;
                    solution.n3 = 1;
                    solution.n2_hs = n2hs;
                    solution.n2_ls = static_cast<uint32_t>(n2ls);
                    solution.n1_hs = n1hs;
                    solution.nc1_ls = static_cast<uint32_t>(nc1);
                    solution.nc2_ls = static_cast<uint32_t>(nc1);
                    solution.fosc_hz = fosc;
                    solution.achieved_hz = static_cast<uint32_t>(
                        (static_cast<uint64_t>(fin_hz) * m) / d);
                    return solution;
                }
            }
        }
    }
    return solution;
}

bool gpsdo_decode_config_image(const uint8_t* report, size_t length,
                               GpsDoDeviceConfig& config) noexcept
{
    config = GpsDoDeviceConfig{};
    if (report == nullptr || length < 44)
        return false;
    const uint8_t* data = report + 1; // data[k] is configuration image byte k
    config.fin_hz = config_le24(data + 2);
    config.n3 = config_le24(data + 5) + 1U;
    config.n2_hs = static_cast<uint32_t>(data[8]) + 4U;
    config.n2_ls = config_le24(data + 9) + 1U;
    config.n1_hs = static_cast<uint32_t>(data[12]) + 4U;
    config.nc1_ls = config_le24(data + 13) + 1U;
    config.nc2_ls = config_le24(data + 16) + 1U;
    config.skew = static_cast<int8_t>(data[19]);
    config.bw = data[20];
    config.output_enabled = data[0] != 0;
    config.drive_ma = static_cast<uint8_t>(((data[1] & 0x03U) + 1U) * 8U);

    const uint8_t timecode = report[42];
    config.timecode_enabled = (timecode & 0x80U) != 0;
    config.timecode_framerate = static_cast<uint8_t>(timecode & 0x07U);
    const uint8_t timezone = report[43];
    const int timezone_signed = timezone <= 48 ? static_cast<int>(timezone)
                                               : static_cast<int>(timezone) - 96;
    config.timezone_quarters = timezone_signed;
    config.timecode_fields_known =
        config.timecode_framerate <= 2 &&
        config.timezone_quarters >= -47 && config.timezone_quarters <= 48;

    const uint64_t denominator = static_cast<uint64_t>(config.n3) *
                                 config.n1_hs * config.nc1_ls;
    config.output_hz = denominator != 0
        ? static_cast<uint32_t>((static_cast<uint64_t>(config.fin_hz) *
                                 config.n2_hs * config.n2_ls) / denominator)
        : 0U;

    const size_t copy = length < sizeof(config.raw) ? length : sizeof(config.raw);
    std::memcpy(config.raw, report, copy);
    config.raw_valid = true;
    return true;
}

bool gpsdo_read_device_config(GpsDoDeviceConfig& config, wchar_t* error,
                              size_t error_capacity) noexcept
{
    config = GpsDoDeviceConfig{};
    if (error == nullptr || error_capacity == 0)
        return false;
    error[0] = L'\0';
    ConfigSession session;
    if (!session.open(error, error_capacity))
        return false;
    return session.read_config(config, error, error_capacity);
}

bool gpsdo_write_device_config(const GpsDoDeviceConfig& desired,
                               wchar_t* error, size_t error_capacity) noexcept
{
    if (error == nullptr || error_capacity == 0)
        return false;
    error[0] = L'\0';

    if (desired.fin_hz < 10000U || desired.fin_hz > 16000000U)
    {
        set_text(error, error_capacity, L"GPS reference frequency must be 10 kHz to 16 MHz.");
        return false;
    }
    if (desired.n3 < 1U || desired.n3 > (1U << 19))
    {
        set_text(error, error_capacity, L"N3 must be between 1 and 524288.");
        return false;
    }
    if (desired.n2_hs < 4U || desired.n2_hs > 11U ||
        desired.n1_hs < 4U || desired.n1_hs > 11U)
    {
        set_text(error, error_capacity, L"N2_HS and N1_HS must be between 4 and 11.");
        return false;
    }
    if (!config_lower_divider_valid(desired.n2_ls, false))
    {
        set_text(error, error_capacity, L"N2_LS must be an even number from 2 to 1048576.");
        return false;
    }
    if (!config_lower_divider_valid(desired.nc1_ls, true) ||
        !config_lower_divider_valid(desired.nc2_ls, true))
    {
        set_text(error, error_capacity, L"NC1_LS and NC2_LS must be even numbers from 2 to 1048576, or 1.");
        return false;
    }
    if (desired.drive_ma != 8 && desired.drive_ma != 16 &&
        desired.drive_ma != 24 && desired.drive_ma != 32)
    {
        set_text(error, error_capacity, L"Drive strength must be 8, 16, 24 or 32 mA.");
        return false;
    }
    const uint64_t numerator = static_cast<uint64_t>(desired.fin_hz) *
                               desired.n2_hs * desired.n2_ls;
    const uint64_t output_denominator = static_cast<uint64_t>(desired.n3) *
                               desired.n1_hs * desired.nc1_ls;
    if (output_denominator == 0 || (numerator % output_denominator) != 0)
    {
        set_text(error, error_capacity, L"The dividers do not produce an exact output frequency; check N3.");
        return false;
    }
    // The oscillator (VCO) runs at fin * n2_hs * n2_ls / n3; the N1_HS and
    // NC1_LS dividers only scale it down to the output.
    if ((numerator % desired.n3) != 0)
    {
        set_text(error, error_capacity, L"N3 does not divide the feedback product exactly.");
        return false;
    }
    const uint64_t fosc = numerator / desired.n3;
    if (fosc < 4850000000ULL || fosc > 6500000000ULL)
    {
        std::swprintf(error, error_capacity,
                      L"Oscillator frequency would be %llu Hz, outside the 4.85-6.5 GHz range the clock supports.",
                      static_cast<unsigned long long>(fosc));
        return false;
    }

    ConfigSession session;
    if (!session.open(error, error_capacity))
        return false;
    GpsDoDeviceConfig current;
    if (!session.read_config(current, error, error_capacity))
        return false;

    if (config_timecode_differ(desired, current) && !kTimecodeWriteSupported)
    {
        set_text(error, error_capacity,
                 L"Timecode settings cannot be written yet (the device's timecode write command is not identified). Nothing was changed.");
        return false;
    }

    const bool write_pll = config_pll_differ(desired, current);
    const bool write_level = desired.drive_ma != current.drive_ma;
    const bool write_output = desired.output_enabled != current.output_enabled;
    if (!write_pll && !write_level && !write_output)
    {
        set_text(error, error_capacity, L"No settings changed.");
        return false;
    }

    // The device needs a short pause after a configuration read before it
    // accepts new commands (the reference implementations observe this too).
    Sleep(15);
    if (write_pll)
    {
        uint8_t payload[19] = {};
        config_put_le24(payload + 0, desired.fin_hz);
        config_put_le24(payload + 3, desired.n3 - 1U);
        payload[6] = static_cast<uint8_t>(desired.n2_hs - 4U);
        config_put_le24(payload + 7, desired.n2_ls - 1U);
        payload[10] = static_cast<uint8_t>(desired.n1_hs - 4U);
        config_put_le24(payload + 11, desired.nc1_ls - 1U);
        config_put_le24(payload + 14, desired.nc2_ls - 1U);
        payload[17] = static_cast<uint8_t>(desired.skew);
        payload[18] = desired.bw;
        if (!config_send_command_retry(session, 0x04, payload, sizeof(payload)))
        {
            set_text(error, error_capacity, L"The GPSDO rejected the PLL settings.");
            return false;
        }
        Sleep(20);
    }
    if (write_level)
    {
        const uint8_t level = static_cast<uint8_t>(desired.drive_ma / 8U - 1U);
        if (!config_send_command_retry(session, 0x03, &level, 1))
        {
            set_text(error, error_capacity, L"The GPSDO rejected the drive strength.");
            return false;
        }
        Sleep(20);
    }
    if (write_output)
    {
        const uint8_t mask = desired.output_enabled ? 0x03U : 0x00U;
        if (!config_send_command_retry(session, 0x01, &mask, 1))
        {
            set_text(error, error_capacity, L"The GPSDO rejected the output enable.");
            return false;
        }
        Sleep(20);
    }

    GpsDoDeviceConfig verified;
    Sleep(30);
    if (!session.read_config(verified, error, error_capacity))
    {
        set_text(error, error_capacity, L"The settings were sent but the GPSDO did not confirm them by readback.");
        return false;
    }
    if (write_pll && config_pll_differ(desired, verified))
    {
        set_text(error, error_capacity, L"PLL readback mismatch: the device reports different divider values.");
        return false;
    }
    if (write_level && verified.drive_ma != desired.drive_ma)
    {
        std::swprintf(error, error_capacity,
                      L"Drive readback mismatch: the device reports %u mA.",
                      static_cast<unsigned>(verified.drive_ma));
        return false;
    }
    if (write_output && verified.output_enabled != desired.output_enabled)
    {
        set_text(error, error_capacity, L"Output enable readback mismatch.");
        return false;
    }
    return true;
}

bool gpsdo_blink_device_led(bool on) noexcept
{
    wchar_t error[256] = {};
    ConfigSession session;
    if (!session.open(error, sizeof(error) / sizeof(error[0])))
        return false;
    // The Mini reports its enabled output stage as mask 0x03; use the same
    // mask for IDENTIFY. If the LED does not blink on this single-output
    // device, 0x01 (OUTPUT1 in the lbgpsdo reference) is the fallback.
    const uint8_t mask = on ? 0x03U : 0x00U;
    return config_send_command_retry(session, 0x02, &mask, 1);
}

int gpsdo_timezone_combo_index(int quarters) noexcept
{
    if (quarters < -47)
        quarters = -47;
    if (quarters > 48)
        quarters = 48;
    return quarters + 47;
}

int8_t gpsdo_timezone_from_combo_index(int index) noexcept
{
    if (index < 0)
        index = 0;
    if (index > 95)
        index = 95;
    return static_cast<int8_t>(index - 47);
}
