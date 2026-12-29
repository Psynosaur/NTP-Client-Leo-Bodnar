#pragma once

// Native USB-HID monitor for the Leo Bodnar Mini GPS Reference Clock
// (LBE-1419, USB 1DD2:2211). It reads u-blox UBX time messages that the
// device forwards over its vendor HID interface.

#include <cstddef>
#include <cstdint>

enum : unsigned
{
    GPSDO_EVENT_CONNECTED    = 1u << 0,
    GPSDO_EVENT_DISCONNECTED = 1u << 1,
    GPSDO_EVENT_PVT          = 1u << 2,
    GPSDO_EVENT_PULSE        = 1u << 3,
    GPSDO_EVENT_STATUS       = 1u << 4,
    GPSDO_EVENT_SAT          = 1u << 5,
};

constexpr unsigned GPSDO_MAX_SATELLITES = 64;
constexpr int GPSDO_MAX_PULSE_WINDOW = 64;

struct GpsDoSatellite
{
    uint8_t gnss_id = 0;
    uint8_t sv_id = 0;
    uint8_t cno = 0;
    int8_t elevation_deg = 0;
    int16_t azimuth_deg = 0;
    bool used = false;
};

struct GpsDoTimePulse
{
    bool valid = false;
    bool time_base_utc = false;
    bool utc_available = false;
    bool raim_active = false;
    bool qerr_valid = false;
    uint16_t week = 0;
    uint32_t tow_ms = 0;
    uint32_t sub_ms = 0;       // fraction of a millisecond, units of 2^-32 ms
    int32_t qerr_ps = 0;
    bool utc_valid = false;
    int64_t utc_unix_ns = 0;   // pulse epoch in UTC (Unix epoch nanoseconds)
    uint64_t received_filetime = 0; // host UTC FILETIME when the reply was read
};

struct GpsDoState
{
    bool connected = false;
    bool streaming = false;
    bool pll_locked = false;
    bool gps_locked = false;
    uint8_t signal_loss = 0;

    uint8_t fix_type = 0;
    uint8_t satellites = 0;
    bool fix_ok = false;
    bool utc_valid = false;
    uint32_t time_acc_ns = 0;
    int64_t utc_unix_ns = 0;    // latest valid NAV-PVT UTC

    // NAV-PVT navigation solution (latest).
    double latitude_deg = 0.0;
    double longitude_deg = 0.0;
    double altitude_m = 0.0;         // height above mean sea level
    double h_acc_m = 0.0;
    double v_acc_m = 0.0;
    double pdop = 0.0;
    double speed_mps = 0.0;
    double heading_deg = 0.0;
    double speed_acc_mps = 0.0;

    bool has_clock = false;
    int32_t clock_bias_ns = 0;
    int32_t clock_drift_nsps = 0;
    uint32_t clock_time_acc_ns = 0;
    uint32_t clock_freq_acc_psps = 0;

    // NAV-SAT satellite list (latest).
    unsigned satellites_in_view = 0;
    unsigned satellites_tracked = 0;
    unsigned satellites_used = 0;
    unsigned satellite_count = 0;
    GpsDoSatellite satellite_list[GPSDO_MAX_SATELLITES];

    GpsDoTimePulse pulse;       // latest UBX-TIM-TP time-pulse message

    bool output_enabled = false;
    uint32_t output_hz = 0;
    uint8_t drive_ma = 0;
    uint32_t firmware_raw = 0;  // e.g. 0x0117 means firmware 1.17

    wchar_t serial[40] = {};
    wchar_t product[80] = {};
    wchar_t manufacturer[64] = {};
    wchar_t message[160] = {};  // connection/diagnostic text
};

using GpsDoCallback = void (*)(void* context, const GpsDoState& state, unsigned events);

const wchar_t* gpsdo_fix_text(uint8_t fix_type) noexcept;

// Robust filter for the rolling pulse-arrival offsets used by the chart and
// the steering loop. The median rejects a late USB reply without the
// max-hold sawtooth that a rolling maximum produces.
double gpsdo_median_pulse_offset(const double* samples, int count) noexcept;

// Decode a 16-byte UBX-TIM-TP payload and convert the next pulse to UTC.
bool gpsdo_parse_timtp(const uint8_t* payload, size_t length, GpsDoTimePulse& pulse) noexcept;

// ---- Device configuration (feature-report level, vendor-equivalent) ----

// Exact PLL divider solution for a target output frequency. The divider
// chain is the Si5351-style scheme of the Mini: f_out = fin * n2_hs * n2_ls
// / (n3 * n1_hs * nc1_ls). Only exact integer solutions are produced.
struct GpsDoPllSolution
{
    bool found = false;
    uint32_t fin_hz = 0;
    uint32_t n3 = 1;
    uint32_t n2_hs = 0;
    uint32_t n2_ls = 0;
    uint32_t n1_hs = 0;
    uint32_t nc1_ls = 0;
    uint32_t nc2_ls = 0;       // copies nc1_ls on the single-output Mini
    uint64_t fosc_hz = 0;      // oscillator (VCO) frequency of the solution
    uint32_t achieved_hz = 0;  // exact output frequency produced
};

// Solve the divider chain for target_hz at fin_hz. Returns found=false when
// no exact solution exists within the hardware limits (fin 10 kHz..16 MHz,
// f_out 450 Hz..808 MHz, n2_hs/n1_hs 4..11, n2_ls/nc1_ls even 2..2^20 or
// nc1_ls=1, oscillator band preferred).
GpsDoPllSolution gpsdo_solve_pll(uint32_t fin_hz, uint32_t target_hz) noexcept;

// Decoded device configuration. Field layout follows the 61-byte feature
// report: [0]=report ID, [1]=output mask, [2]=drive code, [3..5]=fin,
// [6..8]=n3-1, [9]=n2_hs-4, [10..12]=n2_ls-1, [13]=n1_hs-4, [14..16]=nc1_ls-1,
// [17..19]=nc2_ls-1, [20]=skew, [21]=bw, [42]=timecode byte (bit7 enable,
// bits0-2 framerate index 0=24/1=25/2=30 FPS), [43]=timezone in 15-minute
// units (unsigned mod 96), [44..45] reserved.
struct GpsDoDeviceConfig
{
    uint32_t fin_hz = 0;
    uint32_t n3 = 1;
    uint32_t n2_hs = 4;
    uint32_t n2_ls = 1;
    uint32_t n1_hs = 4;
    uint32_t nc1_ls = 1;
    uint32_t nc2_ls = 1;
    int8_t skew = 0;
    uint8_t bw = 0;
    bool output_enabled = false;
    uint8_t drive_ma = 8;               // one of 8/16/24/32
    bool timecode_enabled = false;
    uint8_t timecode_framerate = 0;     // 0=24, 1=25, 2=30 FPS
    int timezone_quarters = 0;       // signed 15-min units, -47..+48
    bool timecode_fields_known = false; // framerate/timezone decoded sanely
    uint32_t output_hz = 0;             // frequency produced by the dividers
    wchar_t serial[40] = {};
    uint32_t firmware_raw = 0;          // e.g. 0x0120 means firmware 1.20
    uint8_t raw[61] = {};               // last feature report read
    bool raw_valid = false;
};

// Pure decoder for the 61-byte feature report image (testable offline).
bool gpsdo_decode_config_image(const uint8_t* report, size_t length,
                               GpsDoDeviceConfig& config) noexcept;

// Opens the device, reads and decodes the configuration. Works alongside
// the running monitor (the HID interface is shared).
bool gpsdo_read_device_config(GpsDoDeviceConfig& config, wchar_t* error,
                              size_t error_capacity) noexcept;

// Validates, writes the changed sections (PLL, drive level, output mask)
// and verifies by readback. Timecode fields are read-only until the
// device's timecode write command is identified; requesting a timecode
// change fails before anything is written.
bool gpsdo_write_device_config(const GpsDoDeviceConfig& desired,
                               wchar_t* error, size_t error_capacity) noexcept;

// Blink the device LED (IDENTIFY command). on=false stops blinking.
bool gpsdo_blink_device_led(bool on) noexcept;

// Timezone combo helpers: index 0 = UTC-11:45 ... 47 = UTC ... 95 = UTC+12:00.
int gpsdo_timezone_combo_index(int quarters) noexcept;
int8_t gpsdo_timezone_from_combo_index(int index) noexcept;

// Background enumerator/reader. Callbacks run on the monitor thread.
class GpsDoMonitor
{
public:
    GpsDoMonitor() noexcept = default;
    ~GpsDoMonitor();
    GpsDoMonitor(const GpsDoMonitor&) = delete;
    GpsDoMonitor& operator=(const GpsDoMonitor&) = delete;

    bool start(GpsDoCallback callback, void* context) noexcept;
    void stop() noexcept;
    bool is_running() const noexcept;

private:
    void* impl_ = nullptr;
};
