// NtpClient.exe: a lean native Win32 NTP client GUI (no NI/CVI runtime).
#include "ntp_core.h"
#include "leo_experimental.h"
#if NTP_LEO_ENABLED
#include "gpsdo.h"
#include "nmea.h"
#include "clock_steer.h"
#endif
#include "chart_window.h"

#include <commctrl.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <process.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <limits>
#include <vector>

namespace
{
enum : int
{
    IDC_SERVER_LABEL = 1001,
    IDC_SERVER_EDIT,
    IDC_INTERVAL_LABEL,
    IDC_INTERVAL_EDIT,
    IDC_SYNC_CHECK,
    IDC_START_STOP,
    IDC_TIME_LABEL,
    IDC_TIME_VALUE,
    IDC_STATUS_LABEL,
    IDC_STATUS_VALUE,
    IDC_DETAIL,
    IDC_METRICS_TITLE,
    IDC_DELAY_LABEL,
    IDC_DELAY_VALUE,
    IDC_OFFSET_LABEL,
    IDC_OFFSET_VALUE,
    IDC_JITTER_LABEL,
    IDC_JITTER_VALUE,
    IDC_DELTA_LABEL,
    IDC_DELTA_VALUE,
    IDC_GPS_TITLE,
    IDC_GPS_DETAIL,
    IDC_GPS_SYNC_CHECK,
    IDC_GPS_DETAILS_BUTTON,
    IDC_SYNC_SETTINGS_BUTTON,
    IDC_NMEA_DETAILS_BUTTON,
};

enum : int
{
    IDC_SET_TARGET_EDIT = 3001,
    IDC_SET_GPSDO_DEADBAND_EDIT,
    IDC_SET_FILTER_WINDOW_EDIT,
    IDC_SET_NTP_DEADBAND_EDIT,
    IDC_SET_NTP_MEDIAN_EDIT,
    IDC_SET_AUTO_CAL_CHECK,
    IDC_SET_LATENCY_EDIT,
    IDC_SET_OK_BUTTON,
    IDC_SET_CANCEL_BUTTON,
    IDC_SET_RATE_STEER_CHECK,
    IDC_SET_RATE_TAU_EDIT,
    IDC_SET_RATE_MAX_PPM_EDIT,
    IDC_SET_CHART_WINDOW_EDIT,
    IDC_SET_GPSDO_DEADBAND_LABEL,
    IDC_SET_FILTER_WINDOW_LABEL,
    IDC_SET_RATE_TAU_LABEL,
    IDC_SET_RATE_MAX_PPM_LABEL,
    IDC_SET_LATENCY_LABEL,
    IDC_SET_CHART_WINDOW_LABEL,
    IDC_SET_LEO_NOTE,
    IDC_SET_GPSDO_STEP_EDIT,
    IDC_SET_GPSDO_PULSE_FRESH_EDIT,
    IDC_SET_GPSDO_CAL_WINDOW_EDIT,
    IDC_SET_GPSDO_CAL_MIN_EDIT,
    IDC_SET_GPSDO_STEP_LABEL,
    IDC_SET_GPSDO_PULSE_FRESH_LABEL,
    IDC_SET_GPSDO_CAL_WINDOW_LABEL,
    IDC_SET_GPSDO_CAL_MIN_LABEL,
    IDC_SET_COMP_MIN_EDIT,
    IDC_SET_COMP_MAX_EDIT,
    IDC_SET_COMP_MIN_LABEL,
    IDC_SET_COMP_MAX_LABEL,
};

enum : int
{
    IDC_FILTER_HISTORY_EDIT = 3401,
    IDC_FILTER_JITTER_EDIT,
    IDC_FILTER_AVG_TRIM_EDIT,
    IDC_FILTER_AVG_TRIM_MIN_EDIT,
    IDC_FILTER_DELAY_WINDOW_EDIT,
    IDC_FILTER_DELAY_WARMUP_EDIT,
    IDC_FILTER_DELAY_EARLY_EDIT,
    IDC_FILTER_DELAY_MIN_EDIT,
    IDC_FILTER_DELAY_FACTOR_EDIT,
    IDC_FILTER_OFFSET_WINDOW_EDIT,
    IDC_FILTER_OFFSET_WARMUP_EDIT,
    IDC_FILTER_OFFSET_EARLY_EDIT,
    IDC_FILTER_OFFSET_MIN_EDIT,
    IDC_FILTER_OFFSET_MAD_EDIT,
    IDC_FILTER_SYNC_DELAY_WINDOW_EDIT,
    IDC_FILTER_SYNC_DELAY_WARMUP_EDIT,
    IDC_FILTER_SYNC_DELAY_EARLY_EDIT,
    IDC_FILTER_SYNC_DELAY_MIN_EDIT,
    IDC_FILTER_SYNC_DELAY_FACTOR_EDIT,
    IDC_FILTER_SYNC_INTERVAL_EDIT,
    IDC_FILTER_QUERY_TIMEOUT_EDIT,
    IDC_FILTER_OK_BUTTON,
    IDC_FILTER_CANCEL_BUTTON,
};

enum : int
{
    IDC_NTP_SERVER_EDIT_1 = 3101,
    IDC_NTP_SERVER_EDIT_2,
    IDC_NTP_SERVER_EDIT_3,
    IDC_NTP_SERVER_EDIT_4,
    IDC_NTP_SERVER_EDIT_5,
    IDC_NTP_SERVERS_OK,
    IDC_NTP_SERVERS_CANCEL,
    IDM_NTP_SERVERS = 3201,
    IDM_SYNC_SETTINGS,
    IDM_NTP_FILTERS = 3204,

    IDC_NTP_REF_STATUS_1 = 3111,
    IDC_NTP_REF_STATUS_2,
    IDC_NTP_REF_STATUS_3,
    IDC_NTP_REF_STATUS_4,
    IDC_NTP_REF_STATUS_5,
    IDC_NTP_REF_OFFSET_1 = 3116,
    IDC_NTP_REF_OFFSET_2,
    IDC_NTP_REF_OFFSET_3,
    IDC_NTP_REF_OFFSET_4,
    IDC_NTP_REF_OFFSET_5,
    IDC_NTP_REF_DELAY_1 = 3121,
    IDC_NTP_REF_DELAY_2,
    IDC_NTP_REF_DELAY_3,
    IDC_NTP_REF_DELAY_4,
    IDC_NTP_REF_DELAY_5,
    IDC_NTP_REF_DIFF_1 = 3126,
    IDC_NTP_REF_DIFF_2,
    IDC_NTP_REF_DIFF_3,
    IDC_NTP_REF_DIFF_4,
    IDC_NTP_REF_DIFF_5,
    IDC_NTP_REF_SUMMARY = 3131,

    IDC_NTP_SERVER_INTERVAL_1 = 3141,
    IDC_NTP_SERVER_INTERVAL_2,
    IDC_NTP_SERVER_INTERVAL_3,
    IDC_NTP_SERVER_INTERVAL_4,
    IDC_NTP_SERVER_INTERVAL_5,

    IDC_NTP_REF_POLLS_1 = 3151,
    IDC_NTP_REF_POLLS_2,
    IDC_NTP_REF_POLLS_3,
    IDC_NTP_REF_POLLS_4,
    IDC_NTP_REF_POLLS_5,

    IDC_NTP_REF_CONSENSUS = 3161
};

enum : int
{
    IDM_DEVICE_SETTINGS = 3203,

    IDC_DEV_SERIAL = 3301,
    IDC_DEV_FREQ_STATUS,
    IDC_DEV_OUTPUT_EDIT,
    IDC_DEV_SET_FREQ_BUTTON,
    IDC_DEV_SOLVED_LABEL,
    IDC_DEV_FIN_EDIT,
    IDC_DEV_OUTPUT_CHECK,
    IDC_DEV_DRIVE_COMBO,
    IDC_DEV_BLINK_BUTTON,
    IDC_DEV_N3_EDIT,
    IDC_DEV_N2HS_EDIT,
    IDC_DEV_N2LS_EDIT,
    IDC_DEV_N1HS_EDIT,
    IDC_DEV_NC1LS_EDIT,
    IDC_DEV_NC2LS_EDIT,
    IDC_DEV_BW_EDIT,
    IDC_DEV_SKEW_EDIT,
    IDC_DEV_TC_CHECK,
    IDC_DEV_TC_FRAMERATE_COMBO,
    IDC_DEV_TC_TIMEZONE_COMBO,
    IDC_DEV_TC_NOTE,
    IDC_DEV_SAVE_BACKUP,
    IDC_DEV_RESTORE_BACKUP,
    IDC_DEV_APPLY,
    IDC_DEV_CANCEL,
    IDC_DEV_STATUS,
};

constexpr UINT WM_APP_RESULT = WM_APP + 1;
constexpr UINT WM_APP_AUTOSTART = WM_APP + 2;
constexpr UINT WM_APP_GPSDO = WM_APP + 3;
constexpr UINT WM_APP_NMEA = WM_APP + 4;
constexpr UINT_PTR kClockTimer = 1;
#if NTP_LEO_ENABLED
// Keep the longest selectable window so the user can widen the view without
// waiting for new samples. Display filtering itself is done per chart.
constexpr uint64_t kHistoryRetentionTicks =
    static_cast<uint64_t>(chart_window::kMaxSeconds) * chart_window::kTicksPerSecond;
constexpr size_t kComparisonMaxSamples = 100000; // 1 hour at the shortest poll interval
#endif
constexpr unsigned kMinIntervalMs = 50;
constexpr unsigned kMaxIntervalMs = 86400000;

constexpr COLORREF kColorBackground = RGB(240, 240, 240);
constexpr COLORREF kColorPanel = RGB(255, 255, 255);
constexpr COLORREF kColorText = RGB(28, 32, 38);
constexpr COLORREF kColorMuted = RGB(88, 98, 110);
constexpr COLORREF kColorChartBackground = RGB(5, 5, 5);
constexpr COLORREF kColorChartText = RGB(232, 232, 232);
constexpr COLORREF kColorChartTitle = RGB(182, 188, 198);
constexpr COLORREF kColorGrid = RGB(52, 52, 52);
constexpr COLORREF kColorZeroBaseline = RGB(150, 156, 166);
constexpr COLORREF kColorBorder = RGB(174, 180, 186);
constexpr COLORREF kColorDelta = RGB(62, 235, 72);
constexpr COLORREF kColorAverage = RGB(255, 219, 40);
constexpr COLORREF kColorJitter = RGB(255, 70, 56);
constexpr COLORREF kColorOk = RGB(0, 142, 62);
constexpr COLORREF kColorWait = RGB(206, 122, 0);
constexpr COLORREF kColorError = RGB(196, 38, 30);
constexpr COLORREF kColorDisabled = RGB(42, 46, 52);

struct StartupOptions
{
    NtpServerList servers;
    bool sync = false;
    bool auto_start = false;

    StartupOptions() noexcept
    {
        ntp_server_list_add(servers, L"192.168.1.127");
        servers.interval_ms[0] = 2000;
    }
};

struct SharedConfig
{
    NtpServerList servers;
    bool sync = false;
    bool ntp_enabled = true;
};

struct ResultMessage
{
    uint64_t generation = 0;
    int server_index = 0;
    NtpQueryResult query;
    bool sync_attempted = false;
    bool sync_ok = false;
    DWORD sync_error = 0;
};

struct ReferenceDelayFilter
{
    double delays[NTP_DELAY_FILTER_WINDOW_MAX] = {};
    int count = 0;
};

struct ReferenceRuntime
{
    bool has_attempt = false;
    bool current_usable = false;
    bool has_usable = false;
    NtpQueryStatus status = NtpQueryStatus::Cancelled;
    double offset_ms = 0.0;
    double delay_ms = 0.0;
    double delta_ms = 0.0;
    unsigned polls = 0;
};

// Latest RFC 5905-style consensus evaluation. The worker thread publishes it
// after every accepted sample; the UI reads it from the servers dialog and
// the status line. Guarded by g_consensus_lock.
struct ConsensusUiSnapshot
{
    NtpConsensusStatus status = NtpConsensusStatus::InsufficientSources;
    bool sync_enabled = false;
    bool evaluated = false;
    double offset_ms = 0.0;
    double consensus_low_ms = 0.0;
    double consensus_high_ms = 0.0;
    int truechimer_count = 0;
    int source_count = 0;
    int majority_needed = 0;
    int best_agreement = 0;
    int min_sources = 3;
    bool fresh[NTP_MAX_SERVERS] = {};
    bool truechimer[NTP_MAX_SERVERS] = {};
    bool excluded[NTP_MAX_SERVERS] = {};
    ULONGLONG updated_tick = 0;
};

SRWLOCK g_consensus_lock = SRWLOCK_INIT;
ConsensusUiSnapshot g_consensus_state;

void publish_consensus_state(const ConsensusUiSnapshot& snapshot) noexcept
{
    AcquireSRWLockExclusive(&g_consensus_lock);
    g_consensus_state = snapshot;
    ReleaseSRWLockExclusive(&g_consensus_lock);
}

ConsensusUiSnapshot read_consensus_state() noexcept
{
    ConsensusUiSnapshot snapshot;
    AcquireSRWLockShared(&g_consensus_lock);
    snapshot = g_consensus_state;
    ReleaseSRWLockShared(&g_consensus_lock);
    return snapshot;
}

void reset_consensus_state() noexcept
{
    AcquireSRWLockExclusive(&g_consensus_lock);
    g_consensus_state = ConsensusUiSnapshot{};
    ReleaseSRWLockExclusive(&g_consensus_lock);
}

#if NTP_LEO_ENABLED
struct GpsDoUiMessage
{
    GpsDoState state;
    unsigned events = 0;
    bool clock_attempted = false;
    bool clock_ok = false;
    bool clock_stepped = false;
    double clock_rate_ppm = 0.0;
    DWORD clock_error = 0;
};

struct NmeaUiMessage
{
    NmeaState state;
    unsigned events = 0;
};
#endif

struct ChartPoint
{
    double delta = 0.0;
    double avg = 0.0;
    double jitter = 0.0;
    double offset_ms = 0.0;
    double delay_ms = 0.0;
    bool delay_usable = true;
    bool usable = true;
    uint64_t utc_filetime = 0;
};

#if NTP_LEO_ENABLED
struct GpsChartPoint
{
    uint64_t utc_filetime = 0;
    double pulse_offset_ms = 0.0;
    double pulse_offset_raw_ms = 0.0;
    double t_acc_ns = 0.0;
    double freq_acc_ppb = 0.0;
    double clock_drift_ppb = 0.0;
    double pulse_qerr_ns = 0.0;
    double pdop = 0.0;
    unsigned satellites = 0;
};
#endif

struct ChartGeometry
{
    RECT outer{};
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;
    double low = 0.0;
    double high = 1.0;
    double step = 0.25;
};

struct ChartVisibility
{
    unsigned main = 0;
    unsigned comparison = 0;
    unsigned accuracy = 0;
    unsigned frequency = 0;
    unsigned satellite = 0;
};

// One chart Y axis: value range, nice tick step and tick count, plus the label
// colour and visibility used by the GPSDO detail charts.
struct DetailAxisSpec
{
    double low = 0.0;
    double high = 1.0;
    double step = 0.0;   // nice tick spacing from chart_window::nice_axis_range
    int ticks = 0;       // tick count including both ends (0 when unusable)
    COLORREF color = kColorChartText;
    bool visible = true;
};

// A frozen Y scale: the axis specs a chart last drew, captured when the user
// clicks its "pin Y" button so incoming samples never rescale the chart
// underneath them. Inactive pins fall back to automatic ranging.
struct DetailAxisPin
{
    bool active = false;
    int axis_count = 0;
    DetailAxisSpec axes[3] = {};
};

struct LegendHitbox
{
    RECT rect{};
    unsigned* hidden_mask = nullptr;
    unsigned bit = 0;
    int kind = 0;                  // 0 = series visibility toggle; 1 = Y-scale pin
    DetailAxisPin* pin = nullptr;  // kind 1: pin state toggled on click
    const DetailAxisSpec* pin_source = nullptr;  // kind 1: axes drawn last frame
    int pin_source_count = 0;      // kind 1: number of axes in pin_source
};

#if NTP_LEO_ENABLED
constexpr int kMaxDetailLegendHits = 16;
#endif
ChartVisibility g_chart_hidden;
LegendHitbox g_main_legend_hits[3] = {};
int g_main_legend_hit_count = 0;
#if NTP_LEO_ENABLED
LegendHitbox g_detail_legend_hits[kMaxDetailLegendHits] = {};

// Latest pointer position inside the GPS details window (window coordinates),
// driving the per-chart value cursor. g_detail_mouse_over is false once the
// pointer leaves the window; charts then show their latest-point tags.
POINT g_detail_mouse{};
bool g_detail_mouse_over = false;

// Y-scale pins for the GPSDO detail charts. Each chart stores the axes it drew
// this frame in its *_now global; the pin button copies them when engaged.
// Comparison chart: one shared axis; accuracy and frequency: two per-series.
DetailAxisPin g_comparison_pin;
DetailAxisPin g_accuracy_pin;
DetailAxisPin g_frequency_pin;
DetailAxisSpec g_comparison_axis_now;
DetailAxisSpec g_accuracy_axes_now[2];
DetailAxisSpec g_frequency_axes_now[2];
int g_detail_legend_hit_count = 0;
#endif

// Fixed Y limits for the comparison chart, from [SyncSettings]
// ComparisonAxisMinMs / ComparisonAxisMaxMs. When a valid pair is set it
// overrides both the pin and automatic scaling. Written by the sync settings
// dialog and read by load/save on the same UI thread that paints the chart.
bool g_comparison_static_set = false;
double g_comparison_static_low = 0.0;
double g_comparison_static_high = 0.0;

bool chart_series_visible(unsigned hidden_mask, int series)
{
    return (hidden_mask & (1u << series)) == 0;
}

StartupOptions g_options;
NtpServerList g_server_list;
bool g_cli_override_server_settings = false;
ReferenceRuntime g_reference_runtime[NTP_MAX_SERVERS];
ReferenceDelayFilter g_reference_delay_filters[NTP_MAX_SERVERS];
int g_reference_count_for_run = 0;
#if NTP_LEO_ENABLED
bool g_remembered_gpsdo_sync = false;
#endif
HWND g_hwnd = nullptr;
HWND g_server_label = nullptr;
HWND g_server_edit = nullptr;
HWND g_interval_label = nullptr;
HWND g_interval_edit = nullptr;
HWND g_sync_check = nullptr;
HWND g_start_stop = nullptr;
HWND g_time_label = nullptr;
HWND g_time_value = nullptr;
HWND g_status_label = nullptr;
HWND g_status_value = nullptr;
HWND g_detail = nullptr;
HWND g_metrics_title = nullptr;
HWND g_delay_label = nullptr;
HWND g_delay_value = nullptr;
HWND g_offset_label = nullptr;
HWND g_offset_value = nullptr;
HWND g_jitter_label = nullptr;
HWND g_jitter_value = nullptr;
HWND g_delta_label = nullptr;
HWND g_delta_value = nullptr;
#if NTP_LEO_ENABLED
HWND g_gps_title = nullptr;
HWND g_gps_detail = nullptr;
HWND g_gps_sync_check = nullptr;
HWND g_gps_details_button = nullptr;
HWND g_gps_details_hwnd = nullptr;
HWND g_nmea_details_button = nullptr;
HWND g_nmea_details_hwnd = nullptr;
#endif
 HWND g_sync_settings_hwnd = nullptr;
HWND g_ntp_filters_hwnd = nullptr;
#if NTP_LEO_ENABLED
HWND g_detail_sync_button = nullptr;
#endif
HWND g_ntp_servers_hwnd = nullptr;
HWND g_ntp_server_edits[NTP_MAX_SERVERS] = {};

HFONT g_font_ui = nullptr;
HFONT g_font_bold = nullptr;
HFONT g_font_value = nullptr;
HFONT g_font_time = nullptr;
HFONT g_font_chart = nullptr;
HBRUSH g_bg_brush = nullptr;
HBRUSH g_white_brush = nullptr;
HPEN g_border_pen = nullptr;

int g_dpi = 96;
bool g_running = false;
unsigned g_ui_interval_ms = 2000;
COLORREF g_status_color = kColorDisabled;
#if NTP_LEO_ENABLED
COLORREF g_gps_color = kColorMuted;
#endif
wchar_t g_last_time_text[32] = {};
RECT g_chart_rect = {0, 0, 1, 1};
std::vector<ChartPoint> g_history;
#if NTP_LEO_ENABLED
std::vector<ChartPoint> g_compare_history;
std::vector<GpsChartPoint> g_gps_history;
bool g_gpsdo_pulse_offset_valid = false;
double g_gpsdo_pulse_offset_ms = 0.0;
double g_gpsdo_pulse_raw_offset_ms = 0.0;
constexpr int kPulseFilterWindow = GPSDO_MAX_PULSE_WINDOW;
double g_gpsdo_pulse_raw_ring[kPulseFilterWindow] = {};
std::atomic<int> g_gpsdo_filter_window{15};
#endif
std::atomic<double> g_sync_target_offset_ms{0.0};
#if NTP_LEO_ENABLED
std::atomic<double> g_gpsdo_steering_deadband_ms{0.5};
std::atomic<double> g_gpsdo_step_threshold_ms{25.0};
std::atomic<double> g_gpsdo_pulse_fresh_ms{2000.0};
std::atomic<int> g_gpsdo_calibration_window{15};
std::atomic<int> g_gpsdo_calibration_min_samples{5};
#endif
std::atomic<double> g_ntp_sync_deadband_ms{0.25};
std::atomic<int> g_ntp_sync_median_samples{3};
SRWLOCK g_ntp_filters_lock = SRWLOCK_INIT;
NtpFilterSettings g_ntp_filters_storage;
std::atomic<uint64_t> g_ntp_filter_generation{0};
#if NTP_LEO_ENABLED
std::atomic<bool> g_pulse_auto_calibrate{true};
std::atomic<double> g_pulse_manual_latency_ms{0.0};
std::atomic<bool> g_gpsdo_rate_steering{true};
std::atomic<double> g_rate_time_constant_s{90.0};
std::atomic<double> g_rate_max_adjustment_ppm{100.0};
std::atomic<int> g_chart_window_seconds{chart_window::kDefaultSeconds};
int g_gpsdo_pulse_raw_count = 0;
int g_gpsdo_pulse_raw_next = 0;
std::atomic<double> g_gpsdo_pulse_latency_ms{0.0};
std::atomic<bool> g_gpsdo_pulse_latency_valid{false};
double g_calibration_samples[kPulseFilterWindow] = {};
int g_calibration_count = 0;
int g_calibration_next = 0;
wchar_t g_gpsdo_calibration_serial[48] = {};
double g_calibration_saved_ms = -1e300;
ULONGLONG g_calibration_save_tick = 0;
#endif
bool g_ntp_enabled_for_run = true;

#if NTP_LEO_ENABLED
bool gpsdo_pulse_is_fresh(const GpsDoState& state);
void update_leo_ui_visibility();
#endif

CRITICAL_SECTION g_state_cs;
bool g_state_cs_ready = false;
bool g_run_requested = false;
std::atomic<uint64_t> g_generation{1};
std::atomic<bool> g_shutdown{false};
SharedConfig g_shared_config;
HANDLE g_wake_event = nullptr;
HANDLE g_worker_thread = nullptr;

#if NTP_LEO_ENABLED
GpsDoMonitor g_gpsdo_monitor;
GpsDoState g_gpsdo_state;
bool g_gpsdo_connected = false;
std::atomic<bool> g_gpsdo_clock_sync{false};
std::atomic<uint64_t> g_gpsdo_sync_generation{0};
bool g_gpsdo_sync_attempted = false;
bool g_gpsdo_sync_ok = false;
DWORD g_gpsdo_sync_error = 0;

NmeaMonitor g_nmea_monitor;
NmeaState g_nmea_state;
NmeaTelemetryHistory g_nmea_history;
std::vector<NmeaEpoch> g_nmea_epoch_scratch;
std::vector<NmeaComPortInfo> g_nmea_com_ports;
int g_nmea_tab = 0;
bool g_nmea_ui_connected = false;
wchar_t g_nmea_saved_port[24] = {};
HWND g_nmea_port_label = nullptr;
HWND g_nmea_port_combo = nullptr;
HWND g_nmea_refresh_button = nullptr;
HWND g_nmea_connect_button = nullptr;
HWND g_nmea_status_label = nullptr;
HWND g_nmea_clear_button = nullptr;
HWND g_nmea_tab_control = nullptr;
RECT g_nmea_chart_rect{};
#endif

int DP(int pixels)
{
    return MulDiv(pixels, g_dpi, 96);
}

bool generation_is_current(uint64_t generation)
{
    if (!g_state_cs_ready)
        return false;
    EnterCriticalSection(&g_state_cs);
    const bool current = g_run_requested && g_generation.load(std::memory_order_acquire) == generation;
    LeaveCriticalSection(&g_state_cs);
    return current;
}

void push_window_sample(double* values, int& count, double value, int window) noexcept
{
    window = std::clamp(window, 1, NTP_DELAY_FILTER_WINDOW_MAX);
    if (count > window)
    {
        std::memmove(values, values + (count - window), static_cast<size_t>(window) * sizeof(double));
        count = window;
    }
    if (count < window)
    {
        values[count++] = value;
        return;
    }
    if (window > 1)
        std::memmove(values, values + 1, static_cast<size_t>(window - 1) * sizeof(double));
    values[window - 1] = value;
}

NtpFilterSettings ntp_filter_settings_snapshot() noexcept
{
    AcquireSRWLockShared(&g_ntp_filters_lock);
    const NtpFilterSettings settings = g_ntp_filters_storage;
    ReleaseSRWLockShared(&g_ntp_filters_lock);
    return settings;
}

void store_ntp_filter_settings(const NtpFilterSettings& settings) noexcept
{
    AcquireSRWLockExclusive(&g_ntp_filters_lock);
    g_ntp_filters_storage = settings;
    ReleaseSRWLockExclusive(&g_ntp_filters_lock);
}

// ---------------------------------------------------------------------------
#if NTP_LEO_ENABLED
// GPSDO clock-rate steering
//
// SetSystemTime only has millisecond resolution. Once the GPSDO path has learned
// the phase error it therefore uses SetSystemTimeAdjustmentPrecise to trim the
// clock rate continuously. SetSystemTime is reserved for acquisition/gross error.
// ---------------------------------------------------------------------------
using GetSystemTimeAdjustmentPreciseProc = BOOL (WINAPI*)(PDWORD64, PDWORD64, PBOOL);
using SetSystemTimeAdjustmentPreciseProc = BOOL (WINAPI*)(DWORD64, BOOL);

struct ClockRateHardware
{
    GetSystemTimeAdjustmentPreciseProc get = nullptr;
    SetSystemTimeAdjustmentPreciseProc set = nullptr;
    bool api_checked = false;
    bool api_available = false;
    bool captured = false;
    bool applied = false;
    DWORD64 original_adjustment = 0;
    DWORD64 original_increment = 0;
    BOOL original_disabled = TRUE;
    double applied_ppm = 0.0;
    RateSteerController controller;
};

struct GpsdoRateAction
{
    bool attempted = false;
    bool ok = false;
    bool stepped = false;
    DWORD error = 0;
    double rate_ppm = 0.0;
};

SRWLOCK g_clock_rate_lock = SRWLOCK_INIT;
ClockRateHardware g_clock_rate;
std::atomic<bool> g_clock_rate_active{false};
std::atomic<double> g_clock_rate_ppm{0.0};

bool ensure_clock_rate_api_locked()
{
    if (g_clock_rate.api_checked)
        return g_clock_rate.api_available;
    g_clock_rate.api_checked = true;
    HMODULE module = GetModuleHandleW(L"kernelbase.dll");
    if (module == nullptr)
        module = LoadLibraryW(L"kernelbase.dll");
    if (module == nullptr)
        return false;
    FARPROC get_proc = GetProcAddress(module, "GetSystemTimeAdjustmentPrecise");
    FARPROC set_proc = GetProcAddress(module, "SetSystemTimeAdjustmentPrecise");
    static_assert(sizeof(get_proc) == sizeof(g_clock_rate.get), "unexpected FARPROC size");
    static_assert(sizeof(set_proc) == sizeof(g_clock_rate.set), "unexpected FARPROC size");
    std::memcpy(&g_clock_rate.get, &get_proc, sizeof(get_proc));
    std::memcpy(&g_clock_rate.set, &set_proc, sizeof(set_proc));
    g_clock_rate.api_available = g_clock_rate.get != nullptr && g_clock_rate.set != nullptr;
    return g_clock_rate.api_available;
}

bool clock_rate_api_available()
{
    AcquireSRWLockExclusive(&g_clock_rate_lock);
    const bool available = ensure_clock_rate_api_locked();
    ReleaseSRWLockExclusive(&g_clock_rate_lock);
    return available;
}

// Caller holds g_clock_rate_lock. Restores the adjustment captured on first use.
bool restore_clock_rate_locked()
{
    if (g_clock_rate.captured && g_clock_rate.applied && g_clock_rate.set != nullptr)
    {
        // Restoring the rate needs the same privilege as changing it. This was
        // missing in v1.5.1, which made STOP leave the last steering rate behind.
        NtpSystemTimePrivilege privilege;
        DWORD privilege_error = 0;
        if (!privilege.enable(&privilege_error))
            return false;
        if (!g_clock_rate.set(g_clock_rate.original_adjustment, g_clock_rate.original_disabled))
            return false;
    }
    g_clock_rate.captured = false;
    g_clock_rate.applied = false;
    g_clock_rate.applied_ppm = 0.0;
    g_clock_rate.controller.reset();
    g_clock_rate_active.store(false, std::memory_order_release);
    g_clock_rate_ppm.store(0.0, std::memory_order_release);
    return true;
}

void clock_rate_restore_and_reset()
{
    AcquireSRWLockExclusive(&g_clock_rate_lock);
    restore_clock_rate_locked();
    ReleaseSRWLockExclusive(&g_clock_rate_lock);
}

// Called only from the GPSDO monitor callback for a completed pulse window.
// The sync-enabled and mode checks are repeated under the lock because the UI
// can stop or reconfigure steering from another thread.
GpsdoRateAction apply_gpsdo_rate_steering(double error_ms)
{
    GpsdoRateAction action;
    AcquireSRWLockExclusive(&g_clock_rate_lock);
    if (!g_gpsdo_clock_sync.load(std::memory_order_acquire) ||
        !g_gpsdo_rate_steering.load(std::memory_order_acquire))
    {
        ReleaseSRWLockExclusive(&g_clock_rate_lock);
        return action;
    }

    RateSteerSettings settings;
    settings.time_constant_s = std::clamp(g_rate_time_constant_s.load(), 10.0, 600.0);
    settings.max_adjustment_ppm = std::clamp(g_rate_max_adjustment_ppm.load(), 1.0, 1000.0);
    settings.deadband_ms = std::max(0.0, g_gpsdo_steering_deadband_ms.load());
    settings.step_threshold_ms = std::clamp(g_gpsdo_step_threshold_ms.load(), 1.0, 1000.0);
    const RateSteerDecision decision =
        g_clock_rate.controller.update(error_ms, GetTickCount64(), settings);

    if (decision.step_requested)
    {
        action.attempted = true;
        action.stepped = true;
        action.ok = ntp_set_system_clock(decision.step_ms, &action.error);
        ReleaseSRWLockExclusive(&g_clock_rate_lock);
        return action;
    }

    action.attempted = true;
    if (!ensure_clock_rate_api_locked())
    {
        action.error = ERROR_CALL_NOT_IMPLEMENTED;
        ReleaseSRWLockExclusive(&g_clock_rate_lock);
        return action;
    }
    NtpSystemTimePrivilege privilege;
    DWORD privilege_error = 0;
    if (!privilege.enable(&privilege_error))
    {
        action.error = privilege_error;
        ReleaseSRWLockExclusive(&g_clock_rate_lock);
        return action;
    }
    DWORD64 adjustment = 0;
    DWORD64 increment = 0;
    BOOL disabled = FALSE;
    if (!g_clock_rate.get(&adjustment, &increment, &disabled) || increment == 0)
    {
        action.error = GetLastError();
        if (action.error == 0)
            action.error = ERROR_INVALID_DATA;
        ReleaseSRWLockExclusive(&g_clock_rate_lock);
        return action;
    }
    if (!g_clock_rate.captured)
    {
        g_clock_rate.original_adjustment = adjustment;
        g_clock_rate.original_increment = increment;
        g_clock_rate.original_disabled = disabled;
        g_clock_rate.captured = true;
    }

    uint64_t desired = 0;
    if (!clock_rate_ticks_for_ppm(increment, decision.adjustment_ppm, &desired))
    {
        action.error = ERROR_INVALID_PARAMETER;
        ReleaseSRWLockExclusive(&g_clock_rate_lock);
        return action;
    }
    if (!g_clock_rate.set(static_cast<DWORD64>(desired), FALSE))
    {
        action.error = GetLastError();
        ReleaseSRWLockExclusive(&g_clock_rate_lock);
        return action;
    }
    g_clock_rate.applied = true;
    g_clock_rate.applied_ppm = clock_rate_effective_ppm(increment, desired);
    g_clock_rate_active.store(true, std::memory_order_release);
    g_clock_rate_ppm.store(g_clock_rate.applied_ppm, std::memory_order_release);
    action.ok = true;
    action.rate_ppm = g_clock_rate.applied_ppm;
    ReleaseSRWLockExclusive(&g_clock_rate_lock);
    return action;
}
#endif

void set_status(const wchar_t* text, COLORREF color)
{
    g_status_color = color;
    if (g_status_value != nullptr)
    {
        SetWindowTextW(g_status_value, text);
        InvalidateRect(g_status_value, nullptr, TRUE);
    }
}

void set_detail(const wchar_t* text)
{
    if (g_detail != nullptr)
        SetWindowTextW(g_detail, text);
}

void set_metric(HWND control, double value)
{
    wchar_t buffer[40] = {};
    if (!std::isfinite(value))
        std::wcscpy(buffer, L"--");
    else if (std::fabs(value) >= 1000000.0)
        std::swprintf(buffer, 40, L"%.0f", value);
    else
        std::swprintf(buffer, 40, L"%.3f", value);
    if (control != nullptr)
        SetWindowTextW(control, buffer);
}

void clear_metrics()
{
    set_metric(g_delay_value, 0.0);
    set_metric(g_offset_value, 0.0);
    set_metric(g_jitter_value, 0.0);
    set_metric(g_delta_value, 0.0);
}

bool is_white_control(HWND control)
{
    const int id = GetDlgCtrlID(control);
    switch (id)
    {
    case IDC_TIME_LABEL:
    case IDC_TIME_VALUE:
    case IDC_STATUS_LABEL:
    case IDC_STATUS_VALUE:
    case IDC_DETAIL:
    case IDC_METRICS_TITLE:
    case IDC_DELAY_LABEL:
    case IDC_DELAY_VALUE:
    case IDC_OFFSET_LABEL:
    case IDC_OFFSET_VALUE:
    case IDC_JITTER_LABEL:
    case IDC_JITTER_VALUE:
    case IDC_DELTA_LABEL:
    case IDC_DELTA_VALUE:
#if NTP_LEO_ENABLED
    case IDC_GPS_TITLE:
    case IDC_GPS_DETAIL:
#endif
        return true;
    default:
        return false;
    }
}

void update_clock_text()
{
    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t buffer[32] = {};
    std::swprintf(buffer, 32, L"%02u:%02u:%02u.%03u",
                  now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    if (std::wcscmp(buffer, g_last_time_text) != 0)
    {
        std::wcscpy(g_last_time_text, buffer);
        if (g_time_value != nullptr)
            SetWindowTextW(g_time_value, buffer);
    }
}

// Experimental Leo Bodnar Mini GPSDO panel: shown only while a device is connected.
// The standard NTP-only build compiles this to false and has no GPSDO controls.
bool leo_panel_visible()
{
#if NTP_LEO_ENABLED
    return g_gpsdo_connected;
#else
    return false;
#endif
}

struct LayoutSnapshot
{
    RECT chart{};
    int margin = 0;
    int panel_y = 0;
    int panel_h = 0;
    int time_x = 0;
    int time_w = 0;
    int metrics_x = 0;
    int metrics_w = 0;
    int gps_x = 0;
    int gps_y = 0;
    int gps_w = 0;
    int gps_h = 0;
};

LayoutSnapshot compute_layout_snapshot(int width, int height)
{
    LayoutSnapshot layout;
    layout.margin = DP(14);
    layout.panel_h = DP(144);
    const int vertical_gap = DP(8);
    const int column_gap = DP(12);
    const int chart_top = DP(12);
    const bool show_leo = leo_panel_visible();
    layout.gps_h = show_leo ? DP(66) : 0;
    layout.gps_x = layout.margin;
    layout.gps_w = std::max(1, width - 2 * layout.margin);
    if (show_leo)
    {
        layout.gps_y = std::max(0, height - layout.margin - layout.gps_h);
        layout.panel_y = std::max(DP(120), layout.gps_y - vertical_gap - layout.panel_h);
    }
    else
    {
        layout.gps_y = 0;
        layout.panel_y = std::max(DP(120), height - layout.margin - layout.panel_h);
    }
    layout.chart.left = layout.margin;
    layout.chart.top = chart_top;
    layout.chart.right = width - layout.margin;
    layout.chart.bottom = std::max(chart_top + DP(120), layout.panel_y - DP(10));
    const int left_width = DP(200);
    layout.metrics_w = DP(252);
    layout.time_x = layout.margin + left_width + column_gap;
    layout.metrics_x = width - layout.margin - layout.metrics_w;
    layout.time_w = layout.metrics_x - column_gap - layout.time_x;
    return layout;
}

void layout_controls(HWND hwnd)
{
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    const LayoutSnapshot layout = compute_layout_snapshot(width, height);
    g_chart_rect = layout.chart;
    const int margin = layout.margin;
    const int panel_y = layout.panel_y;
    const int left_width = DP(200);
    const int metrics_width = layout.metrics_w;
    const int time_x = layout.time_x;
    const int metrics_x = layout.metrics_x;
    const int time_width = layout.time_w;

    MoveWindow(g_server_label, margin, panel_y, left_width, DP(18), TRUE);
    MoveWindow(g_server_edit, margin, panel_y + DP(19), left_width, DP(26), TRUE);
    MoveWindow(g_interval_label, margin, panel_y + DP(52), left_width, DP(18), TRUE);
    MoveWindow(g_interval_edit, margin, panel_y + DP(71), DP(100), DP(26), TRUE);
    MoveWindow(g_start_stop, margin + DP(108), panel_y + DP(70), DP(90), DP(28), TRUE);
    MoveWindow(g_sync_check, margin, panel_y + DP(108), left_width, DP(22), TRUE);

    MoveWindow(g_time_label, time_x + DP(12), panel_y + DP(8), time_width - DP(24), DP(18), TRUE);
    MoveWindow(g_time_value, time_x + DP(10), panel_y + DP(25), time_width - DP(20), DP(44), TRUE);
    MoveWindow(g_status_label, time_x + DP(12), panel_y + DP(82), DP(52), DP(24), TRUE);
    MoveWindow(g_status_value, time_x + DP(67), panel_y + DP(82), time_width - DP(79), DP(24), TRUE);
    MoveWindow(g_detail, time_x + DP(12), panel_y + DP(112), time_width - DP(24), DP(22), TRUE);

    MoveWindow(g_metrics_title, metrics_x + DP(12), panel_y + DP(8), metrics_width - DP(24), DP(18), TRUE);
    const int col1 = metrics_x + DP(12);
    const int col2 = metrics_x + metrics_width / 2 + DP(2);
    const int col_width = metrics_width / 2 - DP(18);
    const int row1 = panel_y + DP(31);
    const int row2 = panel_y + DP(82);
    MoveWindow(g_delay_label, col1, row1, col_width, DP(17), TRUE);
    MoveWindow(g_delay_value, col1, row1 + DP(17), col_width, DP(26), TRUE);
    MoveWindow(g_offset_label, col2, row1, col_width, DP(17), TRUE);
    MoveWindow(g_offset_value, col2, row1 + DP(17), col_width, DP(26), TRUE);
    MoveWindow(g_jitter_label, col1, row2, col_width, DP(17), TRUE);
    MoveWindow(g_jitter_value, col1, row2 + DP(17), col_width, DP(26), TRUE);
    MoveWindow(g_delta_label, col2, row2, col_width, DP(17), TRUE);
    MoveWindow(g_delta_value, col2, row2 + DP(17), col_width, DP(26), TRUE);

#if NTP_LEO_ENABLED
    if (leo_panel_visible())
    {
    const int gps_sync_width = DP(172);
    const int gps_details_width = DP(120);
    const int nmea_details_width = DP(100);
    const int gps_button_gap = DP(6);
    const int gps_title_width = std::max(DP(80), layout.gps_w - gps_sync_width - DP(24));
    MoveWindow(g_gps_title, layout.gps_x + DP(12), layout.gps_y + DP(5),
               gps_title_width, DP(19), TRUE);
    MoveWindow(g_gps_detail, layout.gps_x + DP(12), layout.gps_y + DP(26),
               std::max(DP(80), layout.gps_w - DP(36) - gps_details_width -
                   nmea_details_width - gps_button_gap), DP(19), TRUE);
    MoveWindow(g_gps_sync_check, layout.gps_x + layout.gps_w - gps_sync_width - DP(8),
               layout.gps_y + DP(5), gps_sync_width, DP(22), TRUE);
    const int gps_button_x = layout.gps_x + layout.gps_w - DP(12) -
        gps_details_width - gps_button_gap - nmea_details_width;
    MoveWindow(g_gps_details_button, gps_button_x,
               layout.gps_y + DP(27), gps_details_width, DP(24), TRUE);
    MoveWindow(g_nmea_details_button, gps_button_x + gps_details_width + gps_button_gap,
               layout.gps_y + DP(27), nmea_details_width, DP(24), TRUE);
    }
#endif
}

HWND make_static(const wchar_t* text, int id, DWORD extra_style)
{
    return CreateWindowExW(0, L"STATIC", text,
                           WS_CHILD | WS_VISIBLE | SS_NOPREFIX | extra_style,
                           0, 0, 10, 10, g_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                           GetModuleHandleW(nullptr), nullptr);
}

void make_fonts()
{
    g_font_ui = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_font_bold = CreateFontW(-MulDiv(9, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_font_value = CreateFontW(-MulDiv(12, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_font_time = CreateFontW(-MulDiv(22, g_dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    g_font_chart = CreateFontW(-MulDiv(8, g_dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    g_bg_brush = CreateSolidBrush(kColorBackground);
    g_white_brush = CreateSolidBrush(kColorPanel);
    g_border_pen = CreatePen(PS_SOLID, 1, kColorBorder);
}

void destroy_resources()
{
    if (g_border_pen != nullptr) { DeleteObject(g_border_pen); g_border_pen = nullptr; }
    if (g_white_brush != nullptr) { DeleteObject(g_white_brush); g_white_brush = nullptr; }
    if (g_bg_brush != nullptr) { DeleteObject(g_bg_brush); g_bg_brush = nullptr; }
    if (g_font_chart != nullptr) { DeleteObject(g_font_chart); g_font_chart = nullptr; }
    if (g_font_time != nullptr) { DeleteObject(g_font_time); g_font_time = nullptr; }
    if (g_font_value != nullptr) { DeleteObject(g_font_value); g_font_value = nullptr; }
    if (g_font_bold != nullptr) { DeleteObject(g_font_bold); g_font_bold = nullptr; }
    if (g_font_ui != nullptr) { DeleteObject(g_font_ui); g_font_ui = nullptr; }
}

void add_settings_tooltip(HWND owner, HWND control, const wchar_t* text);

void init_controls(HWND hwnd)
{
    g_server_label = make_static(L"Primary NTP server (optional):", IDC_SERVER_LABEL, 0);
    g_server_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT",
                                    g_server_list.count > 0 ? g_server_list.servers[0] : L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                     0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SERVER_EDIT)),
                                     GetModuleHandleW(nullptr), nullptr);
    SendMessageW(g_server_edit, EM_SETREADONLY, g_server_list.count > 1 ? TRUE : FALSE, 0);
    g_interval_label = make_static(L"Primary interval [ms]:", IDC_INTERVAL_LABEL, 0);
    wchar_t interval_text[24] = {};
    std::swprintf(interval_text, 24, L"%u", g_server_list.interval_ms[0]);
    g_interval_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", interval_text,
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER,
                                      0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INTERVAL_EDIT)),
                                      GetModuleHandleW(nullptr), nullptr);
    g_start_stop = CreateWindowExW(0, L"BUTTON", L"START",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                   0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_START_STOP)),
                                   GetModuleHandleW(nullptr), nullptr);
    g_sync_check = CreateWindowExW(0, L"BUTTON", L"Auto-sync clock",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                   0, 0, 10, 10, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SYNC_CHECK)),
                                   GetModuleHandleW(nullptr), nullptr);
    SendMessageW(g_sync_check, BM_SETCHECK, g_options.sync ? BST_CHECKED : BST_UNCHECKED, 0);

    g_time_label = make_static(L"Local System Time", IDC_TIME_LABEL, 0);
    g_time_value = make_static(L"00:00:00.000", IDC_TIME_VALUE, SS_CENTERIMAGE);
    g_status_label = make_static(L"Status:", IDC_STATUS_LABEL, SS_CENTERIMAGE);
    g_status_value = make_static(L"Disabled", IDC_STATUS_VALUE, SS_CENTERIMAGE);
    g_detail = make_static(L"Ready.", IDC_DETAIL, SS_CENTERIMAGE | SS_ENDELLIPSIS);
    g_metrics_title = make_static(L"Metrics [ms]", IDC_METRICS_TITLE, 0);
    g_delay_label = make_static(L"Delay:", IDC_DELAY_LABEL, 0);
    g_delay_value = make_static(L"0.000", IDC_DELAY_VALUE, 0);
    g_offset_label = make_static(L"Offset:", IDC_OFFSET_LABEL, 0);
    g_offset_value = make_static(L"0.000", IDC_OFFSET_VALUE, 0);
    g_jitter_label = make_static(L"Jitter:", IDC_JITTER_LABEL, 0);
    g_jitter_value = make_static(L"0.000", IDC_JITTER_VALUE, 0);
    g_delta_label = make_static(L"Delta:", IDC_DELTA_LABEL, 0);
    g_delta_value = make_static(L"0.000", IDC_DELTA_VALUE, 0);

#if NTP_LEO_ENABLED
    g_gps_title = make_static(L"GPSDO: searching for Leo Bodnar Mini GPS...",
                              IDC_GPS_TITLE, SS_CENTERIMAGE | SS_ENDELLIPSIS);
    g_gps_detail = make_static(L"USB GPS time pulse support: waiting for the device...",
                               IDC_GPS_DETAIL, SS_CENTERIMAGE | SS_ENDELLIPSIS);
    g_gps_sync_check = CreateWindowExW(0, L"BUTTON", L"Use GPSDO time pulse",
                                       WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
                                       0, 0, 10, 10, hwnd,
                                       reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GPS_SYNC_CHECK)),
                                       GetModuleHandleW(nullptr), nullptr);
    EnableWindow(g_gps_sync_check, FALSE);
    g_gps_details_button = CreateWindowExW(0, L"BUTTON", L"GPS stats && charts",
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                           0, 0, 10, 10, hwnd,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GPS_DETAILS_BUTTON)),
                                           GetModuleHandleW(nullptr), nullptr);
    g_nmea_details_button = CreateWindowExW(0, L"BUTTON", L"NMEA stats...",
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                           0, 0, 10, 10, hwnd,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_DETAILS_BUTTON)),
                                           GetModuleHandleW(nullptr), nullptr);
#endif

    HWND controls[] = {
        g_server_label, g_interval_label, g_sync_check, g_status_label,
        g_detail, g_delay_label, g_offset_label, g_jitter_label, g_delta_label,
#if NTP_LEO_ENABLED
        g_gps_detail, g_gps_sync_check, g_gps_details_button, g_nmea_details_button,
#endif
    };
    for (HWND control : controls)
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    SendMessageW(g_server_edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    SendMessageW(g_interval_edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    SendMessageW(g_start_stop, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_bold), TRUE);
    SendMessageW(g_time_label, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    SendMessageW(g_metrics_title, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    SendMessageW(g_time_value, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_time), TRUE);
    SendMessageW(g_status_label, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_bold), TRUE);
    SendMessageW(g_status_value, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_value), TRUE);
    SendMessageW(g_delay_value, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_value), TRUE);
    SendMessageW(g_offset_value, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_value), TRUE);
    SendMessageW(g_jitter_value, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_value), TRUE);
    SendMessageW(g_delta_value, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_value), TRUE);
#if NTP_LEO_ENABLED
    SendMessageW(g_gps_title, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_bold), TRUE);
    update_leo_ui_visibility();
#endif

    const wchar_t* server_help =
        L"Primary NTP server host name or IP address. Leave it blank only for a GPSDO-only run; "
        L"with multiple references, edit the list in Settings > NTP servers.";
    add_settings_tooltip(hwnd, g_server_label, server_help);
    add_settings_tooltip(hwnd, g_server_edit, server_help);
    const wchar_t* interval_help =
        L"Poll interval for server 1 in milliseconds (50..86400000). Other references use their own "
        L"intervals in Settings > NTP servers.";
    add_settings_tooltip(hwnd, g_interval_label, interval_help);
    add_settings_tooltip(hwnd, g_interval_edit, interval_help);
    add_settings_tooltip(hwnd, g_sync_check,
        L"Set the Windows UTC clock from NTP, or from the GPSDO pulse when selected. Requires an "
        L"elevated process; monitoring still works without elevation.");
#if NTP_LEO_ENABLED
    add_settings_tooltip(hwnd, g_gps_sync_check,
        L"Sync the clock from the connected Leo Bodnar Mini GPSDO instead of NTP. Must be used with "
        L"Auto-sync clock; NTP can still be polled for comparison.");
#endif
}

void draw_panel(HDC dc, int left, int top, int width, int height)
{
    RECT panel{left, top, left + width, top + height};
    FillRect(dc, &panel, g_white_brush);
    HGDIOBJ old_pen = SelectObject(dc, g_border_pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, panel.left, panel.top, panel.right, panel.bottom);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
}

void choose_chart_range(ChartGeometry& geometry)
{
    double data_min = 0.0;
    double data_max = 0.0;
    for (const ChartPoint& point : g_history)
    {
        if (!point.usable)
            continue;
        if (chart_series_visible(g_chart_hidden.main, 0))
        {
            data_min = std::min(data_min, point.delta);
            data_max = std::max(data_max, point.delta);
        }
        if (chart_series_visible(g_chart_hidden.main, 1))
        {
            data_min = std::min(data_min, point.avg);
            data_max = std::max(data_max, point.avg);
        }
        if (chart_series_visible(g_chart_hidden.main, 2))
        {
            data_min = std::min(data_min, point.jitter);
            data_max = std::max(data_max, point.jitter);
        }
    }
    if (data_max - data_min < 1e-9)
        data_max = data_min + 1.0;
    const double raw_step = (data_max - data_min) / 6.0;
    const double magnitude = std::pow(10.0, std::floor(std::log10(raw_step)));
    const double normalised = raw_step / magnitude;
    double multiplier = 10.0;
    if (normalised <= 1.0) multiplier = 1.0;
    else if (normalised <= 2.0) multiplier = 2.0;
    else if (normalised <= 2.5) multiplier = 2.5;
    else if (normalised <= 5.0) multiplier = 5.0;
    double step = multiplier * magnitude;
    double low = std::floor(data_min / step) * step;
    double high = std::ceil(data_max / step) * step;
    int ticks = static_cast<int>(std::lround((high - low) / step));
    while (ticks > 10)
    {
        step *= 2.0;
        low = std::floor(data_min / step) * step;
        high = std::ceil(data_max / step) * step;
        ticks = static_cast<int>(std::lround((high - low) / step));
    }
    if (high <= low)
        high = low + step;
    geometry.low = low;
    geometry.high = high;
    geometry.step = step;
}

void format_chart_value(wchar_t* buffer, size_t count, double value, double step)
{
    if (std::fabs(value) >= 10000000.0)
        std::swprintf(buffer, count, L"%.2e", value);
    else if (step >= 1000.0)
        std::swprintf(buffer, count, L"%.0f", value);
    else if (step >= 0.1)
        std::swprintf(buffer, count, L"%.1f", value);
    else
        std::swprintf(buffer, count, L"%.3f", value);
}

void draw_legend_toggle(HDC dc, int left, int top, bool visible, COLORREF color)
{
    RECT box{left, top, left + DP(12), top + DP(12)};
    HPEN pen = CreatePen(PS_SOLID, std::max(1, DP(1)), visible ? color : kColorMuted);
    const HGDIOBJ old_pen = SelectObject(dc, pen);
    const HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, box.left, box.top, box.right, box.bottom);
    if (visible)
    {
        MoveToEx(dc, left + DP(2), top + DP(6), nullptr);
        LineTo(dc, left + DP(5), top + DP(9));
        LineTo(dc, left + DP(10), top + DP(3));
    }
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

void draw_chart(HDC dc, RECT outer)
{
    g_main_legend_hit_count = 0;
    FillRect(dc, &outer, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    FrameRect(dc, &outer, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));

    int saved = SaveDC(dc);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old_font = SelectObject(dc, g_font_chart);
    SetTextColor(dc, kColorChartText);

    const int axis_left = outer.left + DP(64);
    const int axis_right = outer.right - DP(14);
    const int axis_top = outer.top + DP(28);
    const int axis_bottom = outer.bottom - DP(40);

    HPEN grid_pen = CreatePen(PS_SOLID, 1, kColorGrid);
    HPEN axis_pen = CreatePen(PS_SOLID, 1, RGB(162, 168, 176));
    ChartGeometry geometry;
    geometry.outer = outer;
    geometry.left = axis_left;
    geometry.right = axis_right;
    geometry.top = axis_top;
    geometry.bottom = axis_bottom;
    choose_chart_range(geometry);

    RECT title_rect{outer.left + DP(10), outer.top + DP(6), outer.left + DP(160), outer.top + DP(24)};
    SetTextColor(dc, kColorChartTitle);
    DrawTextW(dc, L"Value [ms]", -1, &title_rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SetTextColor(dc, kColorChartText);

    // Horizontal grid lines and the value axis.
    const int tick_count = std::max(1, static_cast<int>(std::lround((geometry.high - geometry.low) / geometry.step)));
    for (int i = 0; i <= tick_count; ++i)
    {
        const double value = geometry.low + geometry.step * static_cast<double>(i);
        const double fraction = (value - geometry.low) / (geometry.high - geometry.low);
        const int y = axis_bottom - static_cast<int>(std::lround(fraction * static_cast<double>(axis_bottom - axis_top)));
        HGDIOBJ old_pen = SelectObject(dc, grid_pen);
        MoveToEx(dc, axis_left, y, nullptr);
        LineTo(dc, axis_right + 1, y);
        SelectObject(dc, old_pen);
        wchar_t label[40] = {};
        format_chart_value(label, 40, value, geometry.step);
        RECT label_rect{outer.left + DP(4), y - DP(9), axis_left - DP(7), y + DP(9)};
        DrawTextW(dc, label, -1, &label_rect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    for (int i = 0; i <= 6; ++i)
    {
        const int x = axis_left + (axis_right - axis_left) * i / 6;
        HGDIOBJ old_pen = SelectObject(dc, grid_pen);
        MoveToEx(dc, x, axis_top, nullptr);
        LineTo(dc, x, axis_bottom + 1);
        SelectObject(dc, old_pen);
    }

    // Plot outline.
    HGDIOBJ old_pen = SelectObject(dc, axis_pen);
    HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, axis_left, axis_top, axis_right + 1, axis_bottom + 1);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);

    auto map_y = [&geometry, axis_top, axis_bottom](double value)
    {
        const double fraction = (value - geometry.low) / (geometry.high - geometry.low);
        const int y = axis_bottom - static_cast<int>(std::lround(fraction * static_cast<double>(axis_bottom - axis_top)));
        return std::max(axis_top, std::min(axis_bottom, y));
    };
    const int history_samples = std::clamp(ntp_filter_settings_snapshot().history_samples,
                                           NTP_HISTORY_MIN, NTP_HISTORY_MAX);
    auto map_x = [axis_left, axis_right, history_samples](size_t index)
    {
        return axis_left + static_cast<int>(std::lround(
            static_cast<double>(index) * static_cast<double>(axis_right - axis_left) /
            static_cast<double>(history_samples - 1)));
    };

    const int series_width = std::max(1, DP(1));
    if (g_history.empty())
    {
        RECT empty_rect{axis_left, axis_top, axis_right, axis_bottom};
        SetTextColor(dc, RGB(124, 132, 142));
#if NTP_LEO_ENABLED
        const wchar_t* empty_text = (!g_ntp_enabled_for_run && g_running)
            ? L"NTP queries are off for this GPSDO-only run - see GPS stats & charts"
            : L"No NTP samples yet";
#else
        const wchar_t* empty_text = L"No NTP samples yet";
#endif
        DrawTextW(dc, empty_text, -1, &empty_rect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    else
    {
        auto draw_series = [&](int which, COLORREF color)
        {
            if (!chart_series_visible(g_chart_hidden.main, which))
                return;
            HPEN pen = CreatePen(PS_SOLID, series_width, color);
            const HGDIOBJ previous_pen = SelectObject(dc, pen);
            std::vector<POINT> points;
            points.reserve(g_history.size());
            for (size_t i = 0; i < g_history.size(); ++i)
            {
                if (!g_history[i].usable)
                    continue;
                double value = g_history[i].delta;
                if (which == 1) value = g_history[i].avg;
                else if (which == 2) value = g_history[i].jitter;
                points.push_back(POINT{map_x(i), map_y(value)});
            }
            const int old_clip = SaveDC(dc);
            IntersectClipRect(dc, axis_left, axis_top, axis_right + 1, axis_bottom + 1);
            if (points.size() == 1)
            {
                HGDIOBJ brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
                Ellipse(dc, points[0].x - DP(2), points[0].y - DP(2),
                        points[0].x + DP(2) + 1, points[0].y + DP(2) + 1);
                SelectObject(dc, brush);
            }
            else if (points.size() > 1)
            {
                Polyline(dc, points.data(), static_cast<int>(points.size()));
            }
            RestoreDC(dc, old_clip);
            SelectObject(dc, previous_pen);
            DeleteObject(pen);
        };
        bool has_usable = false;
        for (const ChartPoint& point : g_history)
        {
            if (point.usable)
            {
                has_usable = true;
                break;
            }
        }
        const bool any_visible = chart_series_visible(g_chart_hidden.main, 0) ||
            chart_series_visible(g_chart_hidden.main, 1) ||
            chart_series_visible(g_chart_hidden.main, 2);
        if (!has_usable || !any_visible)
        {
            RECT note_rect{axis_left, axis_top, axis_right, axis_bottom};
            SetTextColor(dc, RGB(124, 132, 142));
            DrawTextW(dc, has_usable ? L"All series hidden - click a legend entry to show one"
                                     : L"Waiting for a clean NTP reply below the delay gate",
                      -1, &note_rect,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
        else
        {
            draw_series(0, kColorDelta);
            draw_series(1, kColorAverage);
            draw_series(2, kColorJitter);
        }

        // Time labels under the plot. Slots without data yet are extrapolated.
        for (int i = 0; i <= 6; ++i)
        {
            const size_t slot = static_cast<size_t>((history_samples - 1) * i / 6);
            uint64_t utc_filetime = 0;
            bool valid = true;
            if (slot < g_history.size())
            {
                utc_filetime = g_history[slot].utc_filetime;
            }
            else
            {
                const long long extra_ms = static_cast<long long>(slot - (g_history.size() - 1)) *
                                           static_cast<long long>(g_ui_interval_ms);
                const long long ticks = static_cast<long long>(g_history.back().utc_filetime / 10000ULL);
                const long long target_ticks = ticks + extra_ms;
                utc_filetime = target_ticks > 0 ? static_cast<uint64_t>(target_ticks) * 10000ULL : 0;
            }
            FILETIME utc{};
            utc.dwLowDateTime = static_cast<DWORD>(utc_filetime & 0xffffffffULL);
            utc.dwHighDateTime = static_cast<DWORD>(utc_filetime >> 32);
            FILETIME local{};
            SYSTEMTIME st{};
            wchar_t label[24] = {};
            if (valid && FileTimeToLocalFileTime(&utc, &local) != FALSE &&
                FileTimeToSystemTime(&local, &st) != FALSE)
            {
                std::swprintf(label, 24, L"%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
            }
            else
            {
                std::wcscpy(label, L"--:--:--");
            }
            const int x = axis_left + (axis_right - axis_left) * i / 6;
            const int label_width = DP(64);
            RECT label_rect{x - label_width / 2, axis_bottom + DP(5), x + label_width / 2, axis_bottom + DP(21)};
            if (label_rect.left < outer.left + DP(4))
            {
                label_rect.left = outer.left + DP(4);
                label_rect.right = label_rect.left + label_width;
            }
            if (label_rect.right > outer.right - DP(4))
            {
                label_rect.right = outer.right - DP(4);
                label_rect.left = label_rect.right - label_width;
            }
            DrawTextW(dc, label, -1, &label_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
    }

    RECT time_title_rect{outer.left, outer.bottom - DP(19), outer.right, outer.bottom - DP(2)};
    SetTextColor(dc, kColorChartTitle);
    DrawTextW(dc, L"Time", -1, &time_title_rect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    // The legend is also the per-series visibility control. Hidden series stay
    // out of both the drawing and the y-axis range calculation.
    const int legend_width = DP(128);
    const int legend_height = DP(65);
    RECT legend{outer.right - DP(12) - legend_width, outer.top + DP(10),
                outer.right - DP(12), outer.top + DP(10) + legend_height};
    FillRect(dc, &legend, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    FrameRect(dc, &legend, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    const wchar_t* legend_text[3] = {L"Delta [ms]", L"Delta avg", L"Jitter [ms]"};
    const COLORREF legend_color[3] = {kColorDelta, kColorAverage, kColorJitter};
    for (int i = 0; i < 3; ++i)
    {
        const bool visible = chart_series_visible(g_chart_hidden.main, i);
        const int row_y = legend.top + DP(7) + i * DP(18);
        const COLORREF swatch_color = visible ? legend_color[i] : kColorMuted;
        draw_legend_toggle(dc, legend.left + DP(5), row_y + DP(1), visible, legend_color[i]);
        HPEN pen = CreatePen(PS_SOLID, series_width, swatch_color);
        HGDIOBJ previous_pen = SelectObject(dc, pen);
        MoveToEx(dc, legend.left + DP(22), row_y + DP(7), nullptr);
        LineTo(dc, legend.left + DP(42), row_y + DP(7));
        SelectObject(dc, previous_pen);
        DeleteObject(pen);
        SetTextColor(dc, visible ? kColorChartText : kColorMuted);
        RECT text_rect{legend.left + DP(47), row_y - DP(1), legend.right - DP(3), row_y + DP(15)};
        DrawTextW(dc, legend_text[i], -1, &text_rect, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        g_main_legend_hits[g_main_legend_hit_count++] = LegendHitbox{
            RECT{legend.left + DP(2), row_y - DP(1), legend.right - DP(2), row_y + DP(15)},
            &g_chart_hidden.main, 1u << i};
    }
    SetTextColor(dc, kColorMuted);
    RECT hint_rect{outer.left + DP(170), outer.top + DP(6), legend.left - DP(8), outer.top + DP(24)};
    DrawTextW(dc, L"Click a legend entry to hide/show a line", -1, &hint_rect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetTextColor(dc, kColorChartText);

    SelectObject(dc, old_font);
    RestoreDC(dc, saved);
    DeleteObject(axis_pen);
    DeleteObject(grid_pen);
}

void paint_main(HWND hwnd)
{
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = std::max(1, static_cast<int>(client.right - client.left));
    const int height = std::max(1, static_cast<int>(client.bottom - client.top));
    HDC memory_dc = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    HGDIOBJ old_bitmap = SelectObject(memory_dc, bitmap);
    FillRect(memory_dc, &client, g_bg_brush);
    const LayoutSnapshot layout = compute_layout_snapshot(width, height);
    draw_chart(memory_dc, layout.chart);
    draw_panel(memory_dc, layout.time_x, layout.panel_y, layout.time_w, layout.panel_h);
    draw_panel(memory_dc, layout.metrics_x, layout.panel_y, layout.metrics_w, layout.panel_h);
#if NTP_LEO_ENABLED
    if (leo_panel_visible())
        draw_panel(memory_dc, layout.gps_x, layout.gps_y, layout.gps_w, layout.gps_h);
#endif

    BitBlt(dc, 0, 0, width, height, memory_dc, 0, 0, SRCCOPY);
    SelectObject(memory_dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory_dc);
    EndPaint(hwnd, &ps);
}

// One consensus vote per reference: the latest delay-gated sample plus the
// tick it arrived on. A slot drops out of the consensus once its sample is
// older than the freshness window (see consensus_freshness_limit_ms).
struct WorkerConsensusSlot
{
    bool valid = false;
    double offset_ms = 0.0;
    double delay_ms = 0.0;
    double jitter_ms = 0.0;
    unsigned stratum = 0;
    ULONGLONG updated_tick = 0;
    double delays[NTP_DELAY_FILTER_WINDOW_MAX] = {};
    int delay_count = 0;
};

// A reference participates in the consensus while its latest good sample is
// at most this old: at least two full poll cycles so a server never flickers
// out between its own replies, capped so a very slow reference cannot keep
// a badly stale offset in the vote for long (local-clock drift makes old
// offsets less comparable over time).
ULONGLONG consensus_freshness_limit_ms(unsigned interval_ms) noexcept
{
    const ULONGLONG two_cycles = 2ULL * static_cast<ULONGLONG>(std::clamp(interval_ms,
                                                                          static_cast<unsigned>(kMinIntervalMs),
                                                                          static_cast<unsigned>(kMaxIntervalMs)));
    const ULONGLONG minimum = 120000ULL;
    const ULONGLONG maximum = 600000ULL;
    return std::clamp(two_cycles, minimum, maximum);
}

unsigned __stdcall worker_main(void*)
{
    NtpClient clients[NTP_MAX_SERVERS];
    uint64_t active_generation = 0;
    ULONGLONG next_due[NTP_MAX_SERVERS] = {};
    WorkerConsensusSlot consensus_slots[NTP_MAX_SERVERS] = {};
    double offset_samples[15] = {};
    int offset_count = 0;
    bool synced_once = false;
    ULONGLONG last_sync_tick = 0;
    uint64_t seen_filter_generation = 0;
    for (;;)
    {
        SharedConfig config{};
        uint64_t generation = 0;
        bool run = false;
        if (g_shutdown.load(std::memory_order_acquire))
            break;
        EnterCriticalSection(&g_state_cs);
        run = g_run_requested;
        generation = g_generation.load(std::memory_order_acquire);
        std::memcpy(&config, &g_shared_config, sizeof(config));
        LeaveCriticalSection(&g_state_cs);
        if (g_shutdown.load(std::memory_order_acquire))
            break;
        if (!run)
        {
            WaitForSingleObject(g_wake_event, INFINITE);
            continue;
        }
        if (generation != active_generation)
        {
            for (NtpClient& client : clients)
                client.reset();
            active_generation = generation;
            offset_count = 0;
            synced_once = false;
            last_sync_tick = 0;
            for (WorkerConsensusSlot& slot : consensus_slots)
                slot = WorkerConsensusSlot{};
            for (ULONGLONG& due : next_due)
                due = 0; // all configured references are sampled on a new run
        }
        const uint64_t filter_generation = g_ntp_filter_generation.load(std::memory_order_acquire);
        if (filter_generation != seen_filter_generation)
        {
            seen_filter_generation = filter_generation;
            offset_count = 0;
            synced_once = false;
            last_sync_tick = 0;
            for (WorkerConsensusSlot& slot : consensus_slots)
                slot = WorkerConsensusSlot{};
        }
        const int server_count = std::clamp(config.servers.count, 0, NTP_MAX_SERVERS);
        if (!config.ntp_enabled || server_count == 0)
        {
            WaitForSingleObject(g_wake_event, INFINITE);
            continue;
        }

        // Each reference has its own due time. A slow public server (or a
        // long configured interval) must not force the primary or other
        // references into a shared, too-fast poll cadence.
        ULONGLONG now = GetTickCount64();
        int server_index = -1;
        for (int i = 0; i < server_count; ++i)
        {
            if (next_due[i] == 0 || next_due[i] <= now)
            {
                server_index = i;
                break;
            }
        }
        if (server_index < 0)
        {
            ULONGLONG soonest = UINT64_MAX;
            for (int i = 0; i < server_count; ++i)
                soonest = std::min(soonest, next_due[i]);
            const ULONGLONG wait_ms = soonest > now ? soonest - now : 0;
            const DWORD timeout = wait_ms > 60000 ? 60000 : static_cast<DWORD>(wait_ms);
            WaitForSingleObject(g_wake_event, timeout);
            continue;
        }

        auto small_median = [](const double* values, int count) -> double
        {
            double copy[15];
            for (int i = 0; i < count && i < 15; ++i)
                copy[i] = values[i];
            std::sort(copy, copy + count);
            return copy[count / 2];
        };

        const NtpFilterSettings filters = ntp_filter_settings_snapshot();
        clients[server_index].set_jitter_window(filters.jitter_window_samples);
        const unsigned query_timeout = static_cast<unsigned>(std::clamp(
            filters.query_timeout_ms, NTP_QUERY_TIMEOUT_MIN_MS, NTP_QUERY_TIMEOUT_MAX_MS));
        NtpQueryResult result = clients[server_index].query(
            config.servers.servers[server_index], query_timeout,
            &g_generation, generation);
        if (result.status == NtpQueryStatus::Cancelled ||
            !generation_is_current(generation))
            continue;

        // Every reference feeds its own delay-gated consensus slot: the
        // latest gate-passing sample plus the tick it arrived on. The primary
        // is gated with the sync delay settings, the extras with the display
        // delay settings, mirroring what the UI shows per reference.
        bool slot_updated = false;
        if (result.status == NtpQueryStatus::Ok)
        {
            WorkerConsensusSlot& slot = consensus_slots[server_index];
            const NtpDelayFilterSettings& gate =
                server_index == 0 ? filters.sync_delay : filters.display_delay;
            push_window_sample(slot.delays, slot.delay_count, result.sample.delay_ms,
                               gate.window_samples);
            // The primary keeps the strict sync delay gate (it is tuned for a
            // LAN and governs clock-affecting samples); comparison references
            // use the lenient warm-up gate so an Internet reference joins the
            // consensus from its first reply, exactly as the dialog shows it.
            const bool gate_ok = server_index == 0
                ? ntp_delay_passes_filter(slot.delays, slot.delay_count, gate)
                : ntp_reference_delay_passes_filter(slot.delays, slot.delay_count, gate);
            if (gate_ok)
            {
                slot.valid = true;
                slot.offset_ms = result.sample.offset_ms;
                slot.delay_ms = result.sample.delay_ms;
                slot.jitter_ms = result.sample.jitter_ms;
                slot.stratum = result.sample.stratum;
                slot.updated_tick = GetTickCount64();
                slot_updated = true;
            }
        }

        // RFC 5905-style consensus over the fresh slots: error intervals,
        // majority intersection to reject falsetickers, then one weighted
        // truechimer combination. The combined offset - never a single
        // server's offset - is what may set the clock when consensus holds.
        NtpConsensusSource consensus_sources[NTP_MAX_SERVERS] = {};
        int consensus_source_server[NTP_MAX_SERVERS] = {};
        int consensus_source_count = 0;
        const ULONGLONG consensus_now = GetTickCount64();
        for (int i = 0; i < server_count; ++i)
        {
            const WorkerConsensusSlot& slot = consensus_slots[i];
            if (!slot.valid)
                continue;
            if (consensus_now - slot.updated_tick >
                consensus_freshness_limit_ms(config.servers.interval_ms[i]))
                continue;
            consensus_source_server[consensus_source_count] = i;
            consensus_sources[consensus_source_count] = NtpConsensusSource{
                slot.offset_ms, slot.delay_ms, slot.jitter_ms, slot.stratum};
            ++consensus_source_count;
        }
        const NtpConsensusResult consensus =
            ntp_compute_consensus(consensus_sources, consensus_source_count, filters.consensus);

        ConsensusUiSnapshot snapshot;
        snapshot.status = consensus.status;
        snapshot.sync_enabled = config.sync;
        snapshot.evaluated = true;
        snapshot.offset_ms = consensus.offset_ms;
        snapshot.consensus_low_ms = consensus.consensus_low_ms;
        snapshot.consensus_high_ms = consensus.consensus_high_ms;
        snapshot.truechimer_count = consensus.truechimer_count;
        snapshot.source_count = consensus.source_count;
        snapshot.majority_needed = consensus.majority_needed;
        snapshot.best_agreement = consensus.best_agreement;
        snapshot.min_sources =
            std::clamp(filters.consensus.min_sources, 2, NTP_CONSENSUS_MAX_SOURCES);
        snapshot.updated_tick = consensus_now;
        for (int j = 0; j < consensus_source_count; ++j)
        {
            const int server = consensus_source_server[j];
            snapshot.fresh[server] = true;
            snapshot.truechimer[server] = consensus.truechimer[j];
            snapshot.excluded[server] = !consensus.truechimer[j];
        }
        publish_consensus_state(snapshot);

        bool sync_attempted = false;
        bool sync_ok = false;
        DWORD sync_error = 0;
        if (config.sync && result.status == NtpQueryStatus::Ok)
        {
            const ULONGLONG now_tick = GetTickCount64();
            const ULONGLONG min_interval = static_cast<ULONGLONG>(
                std::max(0, filters.sync_min_interval_ms));
            const bool sync_rate_ok = last_sync_tick == 0 || now_tick - last_sync_tick >= min_interval;
            const double deadband = std::max(0.0, g_ntp_sync_deadband_ms.load());
            if (consensus.status == NtpConsensusStatus::Ok && sync_rate_ok)
            {
                // Consensus mode: the single combined truechimer correction
                // steers the clock. A reference excluded as a falseticker
                // cannot set it on its own.
                const double correction = consensus.offset_ms - g_sync_target_offset_ms.load();
                if (!synced_once || std::fabs(correction) >= deadband)
                {
                    sync_attempted = true;
                    sync_ok = ntp_set_system_clock(correction, &sync_error);
                    if (sync_ok)
                    {
                        synced_once = true;
                        last_sync_tick = now_tick;
                    }
                }
            }
            else if (consensus.status == NtpConsensusStatus::InsufficientSources &&
                     server_index == 0 && slot_updated && sync_rate_ok)
            {
                // Fallback: fewer fresh references than the consensus minimum
                // (for example the default single-server setup). Keep the
                // primary-only median correction; the UI labels this state
                // as consensus standby. NoConsensus never syncs (RFC 5905).
                push_window_sample(offset_samples, offset_count, result.sample.offset_ms, 15);
                const int median_samples = std::clamp(g_ntp_sync_median_samples.load(), 1, 15);
                if (offset_count >= median_samples)
                {
                    double recent[15] = {};
                    for (int i = 0; i < median_samples; ++i)
                        recent[i] = offset_samples[offset_count - median_samples + i];
                    const double median_offset = small_median(recent, median_samples);
                    const double correction = median_offset - g_sync_target_offset_ms.load();
                    if (!synced_once || std::fabs(correction) >= deadband)
                    {
                        sync_attempted = true;
                        sync_ok = ntp_set_system_clock(correction, &sync_error);
                        if (sync_ok)
                        {
                            synced_once = true;
                            offset_count = 0;
                            last_sync_tick = now_tick;
                        }
                    }
                }
            }
        }
        if (sync_attempted && !generation_is_current(generation))
            continue;

        ResultMessage* message = new ResultMessage();
        message->generation = generation;
        message->server_index = server_index;
        message->query = result;
        message->sync_attempted = sync_attempted;
        message->sync_ok = sync_ok;
        message->sync_error = sync_error;
        if (!PostMessageW(g_hwnd, WM_APP_RESULT, 0, reinterpret_cast<LPARAM>(message)))
            delete message;

        const unsigned interval_ms = std::clamp(config.servers.interval_ms[server_index],
                                                kMinIntervalMs, kMaxIntervalMs);
        next_due[server_index] = GetTickCount64() + interval_ms;
    }
    return 0;
}

enum class HistoryResult
{
    Accepted,
    DelayRejected,
    OffsetRejected,
};

HistoryResult append_history(const NtpSample& sample)
{
    const NtpFilterSettings filters = ntp_filter_settings_snapshot();
    const int history_limit = std::clamp(filters.history_samples, NTP_HISTORY_MIN, NTP_HISTORY_MAX);
    const NtpDelayFilterSettings& display_delay = filters.display_delay;
    const NtpOffsetFilterSettings& offset_gate = filters.offset;
    ChartPoint point;
    point.delta = sample.delta_ms;
    point.offset_ms = sample.offset_ms;
    point.delay_ms = sample.delay_ms;
    point.utc_filetime = sample.server_time_filetime;
    g_history.push_back(point);
    if (g_history.size() > static_cast<size_t>(history_limit))
        g_history.erase(g_history.begin());

    // NTP replies delayed in the network stack or server queue can arrive
    // 100+ ms late. Their delay error also makes offset and delta look worse,
    // so gate them against the median delay before updating the readings.
    const size_t recent = std::min<size_t>(g_history.size(),
        static_cast<size_t>(display_delay.window_samples));
    double delays[NTP_DELAY_FILTER_WINDOW_MAX] = {};
    for (size_t i = 0; i < recent; ++i)
        delays[i] = g_history[g_history.size() - recent + i].delay_ms;
    const bool delay_ok = ntp_delay_passes_filter(delays, static_cast<int>(recent), display_delay);
    g_history.back().delay_usable = delay_ok;

    // A one-second server timestamp glitch leaves delay normal, so the delay
    // gate cannot catch it. Compare the offset with recent delay-clean replies
    // as well. Keeping offset-rejected points in this window lets a real,
    // sustained step become the majority and pass; an isolated jump cannot.
    bool offset_ok = true;
    if (delay_ok)
    {
        double offsets[NTP_OFFSET_FILTER_WINDOW_MAX] = {};
        int offset_count = 0;
        const int offset_window = std::clamp(offset_gate.window_samples,
            2, NTP_OFFSET_FILTER_WINDOW_MAX);
        for (size_t i = g_history.size();
             i-- > 0 && offset_count < offset_window; )
        {
            if (!g_history[i].delay_usable)
                continue;
            offsets[NTP_OFFSET_FILTER_WINDOW_MAX - 1 - offset_count] = g_history[i].offset_ms;
            ++offset_count;
        }
        offset_ok = ntp_offset_passes_filter(
            offsets + (NTP_OFFSET_FILTER_WINDOW_MAX - offset_count), offset_count, offset_gate);
    }
    g_history.back().usable = delay_ok && offset_ok;

    // Keep the chart and the derivative readings free of rejected replies:
    // Delta avg uses accepted samples, and Jitter compares consecutive
    // accepted delays within the configured windows.
    double sum = 0.0;
    std::vector<double> accepted_deltas;
    accepted_deltas.reserve(g_history.size());
    for (const ChartPoint& entry : g_history)
    {
        if (!entry.usable)
            continue;
        sum += entry.delta;
        accepted_deltas.push_back(entry.delta);
    }
    const int accepted = static_cast<int>(accepted_deltas.size());
    const int trim = std::clamp(filters.delta_average_trim_count, 0, NTP_TRIM_MAX);
    const int trim_min = std::clamp(filters.delta_average_trim_min_samples, 1, history_limit);
    double average = accepted > 0 ? sum / static_cast<double>(accepted) : 0.0;
    if (trim > 0 && accepted >= trim_min && accepted > 2 * trim)
    {
        std::sort(accepted_deltas.begin(), accepted_deltas.end());
        double trimmed_sum = 0.0;
        for (int i = trim; i < accepted - trim; ++i)
            trimmed_sum += accepted_deltas[static_cast<size_t>(i)];
        average = trimmed_sum / static_cast<double>(accepted - 2 * trim);
    }
    g_history.back().avg = average;
    double jitter_sum = 0.0;
    double previous_delay = 0.0;
    bool have_previous = false;
    int seen = 0;
    int differences = 0;
    const int jitter_window = std::clamp(filters.jitter_window_samples,
        2, static_cast<int>(NTP_JITTER_WINDOW_MAX));
    for (size_t i = g_history.size(); i-- > 0 && seen < jitter_window; )
    {
        if (!g_history[i].usable)
            continue;
        if (have_previous)
        {
            jitter_sum += std::fabs(g_history[i].delay_ms - previous_delay);
            ++differences;
        }
        previous_delay = g_history[i].delay_ms;
        have_previous = true;
        ++seen;
    }
    g_history.back().jitter = differences > 0
        ? jitter_sum / static_cast<double>(differences) : 0.0;

#if NTP_LEO_ENABLED
    g_compare_history.push_back(g_history.back());
    while (g_compare_history.size() > 1 &&
           g_compare_history.back().utc_filetime > g_compare_history.front().utc_filetime &&
           g_compare_history.back().utc_filetime - g_compare_history.front().utc_filetime >
               kHistoryRetentionTicks)
        g_compare_history.erase(g_compare_history.begin());
    while (g_compare_history.size() > kComparisonMaxSamples)
        g_compare_history.erase(g_compare_history.begin());
#endif
    if (!delay_ok)
        return HistoryResult::DelayRejected;
    if (!offset_ok)
        return HistoryResult::OffsetRejected;
    return HistoryResult::Accepted;
}

// Settings are per-user and live outside the application directory. Keeping them
// in AppData means replacing the executable or running from a build folder does
// not lose (or require copying) the calibration. NTPCLIENT_CONFIG_DIR is an
// explicit test/portable override; when it is set, legacy migration is skipped.
enum class ConfigOverrideMode { Absent, Valid, Invalid };
bool g_config_storage_failed = false;
bool g_config_migration_failed = false;

ConfigOverrideMode config_override_directory(wchar_t* directory, size_t capacity)
{
    if (directory == nullptr || capacity == 0)
        return ConfigOverrideMode::Invalid;
    SetLastError(ERROR_SUCCESS);
    const DWORD length = GetEnvironmentVariableW(L"NTPCLIENT_CONFIG_DIR", directory,
                                                  static_cast<DWORD>(capacity));
    if (length == 0)
        return GetLastError() == ERROR_ENVVAR_NOT_FOUND ? ConfigOverrideMode::Absent
                                                         : ConfigOverrideMode::Invalid;
    if (length >= capacity)
        return ConfigOverrideMode::Invalid;
    while (length > 3 && (directory[length - 1] == L'\\' || directory[length - 1] == L'/'))
        directory[length - 1] = L'\0';
    if (directory[0] == L'\0')
        return ConfigOverrideMode::Invalid;
    return ConfigOverrideMode::Valid;
}

bool ensure_config_directory(const wchar_t* directory)
{
    if (directory == nullptr || directory[0] == L'\0')
        return false;
    if (CreateDirectoryW(directory, nullptr))
        return true;
    if (GetLastError() != ERROR_ALREADY_EXISTS)
        return false;
    const DWORD attributes = GetFileAttributesW(directory);
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

bool config_directory(wchar_t* directory, size_t capacity)
{
    const ConfigOverrideMode mode = config_override_directory(directory, capacity);
    if (mode == ConfigOverrideMode::Invalid)
        return false;
    if (mode == ConfigOverrideMode::Valid)
        return ensure_config_directory(directory);
    wchar_t base[MAX_PATH + 1] = {};
    if (SHGetFolderPathW(nullptr, CSIDL_APPDATA | CSIDL_FLAG_CREATE, nullptr,
                         SHGFP_TYPE_CURRENT, base) != S_OK)
        return false;
    const int written = std::swprintf(directory, capacity, L"%ls\\NtpClient", base);
    if (written <= 0 || static_cast<size_t>(written) >= capacity)
        return false;
    return ensure_config_directory(directory);
}

bool settings_ini_path(wchar_t* path, size_t capacity)
{
    if (g_config_storage_failed || g_config_migration_failed)
        return false;
    wchar_t directory[400] = {};
    if (!config_directory(directory, 400))
    {
        g_config_storage_failed = true;
        return false;
    }
    const int written = std::swprintf(path, capacity, L"%ls\\gpsdo-calibration.ini", directory);
    return written > 0 && static_cast<size_t>(written) < capacity;
}

// Existing builds stored settings beside the executable. Copy that file once
// into the new per-user location (leaving the old file untouched for rollback).
void migrate_legacy_config()
{
    wchar_t override_directory[400] = {};
    const ConfigOverrideMode mode = config_override_directory(override_directory, 400);
    if (mode == ConfigOverrideMode::Invalid)
    {
        g_config_storage_failed = true;
        return;
    }
    if (mode == ConfigOverrideMode::Valid)
        return;
    wchar_t target[400] = {};
    if (!settings_ini_path(target, 400))
        return;
    if (GetFileAttributesW(target) != INVALID_FILE_ATTRIBUTES)
        return;
    wchar_t module[512] = {};
    const DWORD module_length = GetModuleFileNameW(nullptr, module, 512);
    if (module_length == 0 || module_length >= 512)
        return;
    wchar_t* slash = std::wcsrchr(module, L'\\');
    if (slash == nullptr)
        return;
    *slash = L'\0';
    wchar_t legacy[600] = {};
    if (std::swprintf(legacy, 600, L"%ls\\gpsdo-calibration.ini", module) <= 0 ||
        _wcsicmp(legacy, target) == 0)
        return;
    if (GetFileAttributesW(legacy) == INVALID_FILE_ATTRIBUTES)
        return;
    if (!CopyFileW(legacy, target, FALSE))
    {
        // Do not let a later default save create a fresh AppData INI and thereby
        // suppress a retry of this migration on the next start.
        g_config_migration_failed = true;
        g_config_storage_failed = true;
    }
}

#if NTP_LEO_ENABLED
void load_gpsdo_pulse_calibration()
{
    g_gpsdo_pulse_latency_valid.store(false);
    g_calibration_count = 0;
    g_calibration_next = 0;
    g_calibration_saved_ms = -1e300;
    g_calibration_save_tick = 0;
    if (!g_pulse_auto_calibrate.load())
    {
        g_gpsdo_pulse_latency_ms.store(g_pulse_manual_latency_ms.load());
        g_gpsdo_pulse_latency_valid.store(true);
        return;
    }
    if (g_gpsdo_calibration_serial[0] == L'\0')
        return;
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400))
        return;
    wchar_t text[64] = {};
    GetPrivateProfileStringW(g_gpsdo_calibration_serial, L"pulse_latency_ms", L"", text, 64, path);
    if (text[0] == L'\0')
        return;
    wchar_t* end = nullptr;
    errno = 0;
    const double value = std::wcstod(text, &end);
    if (errno == 0 && end != text && *end == L'\0' && std::isfinite(value) &&
        value >= 0.0 && value <= 50.0)
    {
        g_gpsdo_pulse_latency_ms.store(value);
        g_gpsdo_pulse_latency_valid.store(true);
        g_calibration_saved_ms = value;
    }
}

void save_gpsdo_pulse_calibration(double value)
{
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400) || g_gpsdo_calibration_serial[0] == L'\0')
        return;
    wchar_t text[64] = {};
    std::swprintf(text, 64, L"%.4f", value);
    if (WritePrivateProfileStringW(g_gpsdo_calibration_serial, L"pulse_latency_ms", text, path))
    {
        g_calibration_saved_ms = value;
        g_calibration_save_tick = GetTickCount64();
    }
}

void apply_pulse_latency_to_history()
{
    const bool calibrated = g_gpsdo_pulse_latency_valid.load();
    const double latency = calibrated ? g_gpsdo_pulse_latency_ms.load() : 0.0;
    for (GpsChartPoint& point : g_gps_history)
        point.pulse_offset_ms = point.pulse_offset_raw_ms + latency;
    if (g_gpsdo_pulse_offset_valid)
        g_gpsdo_pulse_offset_ms = g_gpsdo_pulse_raw_offset_ms + latency;
}

void update_gpsdo_pulse_calibration(const NtpSample& sample)
{
    if (!g_pulse_auto_calibrate.load())
        return;
    if (!g_gpsdo_connected || !g_gpsdo_pulse_offset_valid)
        return;
    if (!gpsdo_pulse_is_fresh(g_gpsdo_state))
        return;
    if (g_history.empty() || !g_history.back().usable)
        return;
    const double latency = sample.offset_ms - g_gpsdo_pulse_raw_offset_ms;
    if (!std::isfinite(latency) || latency < 0.0 || latency > 50.0)
        return;
    const int window = std::clamp(g_gpsdo_calibration_window.load(), 3, kPulseFilterWindow);
    const int min_samples = std::clamp(g_gpsdo_calibration_min_samples.load(), 2, window);
    if (g_calibration_count > window)
    {
        g_calibration_count = 0;
        g_calibration_next = 0;
    }
    g_calibration_samples[g_calibration_next] = latency;
    g_calibration_next = (g_calibration_next + 1) % window;
    if (g_calibration_count < window)
        ++g_calibration_count;
    if (g_calibration_count < min_samples)
        return;
    double sorted[kPulseFilterWindow] = {};
    for (int i = 0; i < g_calibration_count; ++i)
        sorted[i] = g_calibration_samples[i];
    std::sort(sorted, sorted + g_calibration_count);
    const double median = sorted[g_calibration_count / 2];
    g_gpsdo_pulse_latency_ms.store(median);
    g_gpsdo_pulse_latency_valid.store(true);
    apply_pulse_latency_to_history();
    const ULONGLONG now = GetTickCount64();
    if (g_calibration_saved_ms < -1e200 || std::fabs(median - g_calibration_saved_ms) > 0.02 ||
        now - g_calibration_save_tick > 30000)
        save_gpsdo_pulse_calibration(median);
}
#endif

bool read_ini_double(const wchar_t* section, const wchar_t* key, const wchar_t* path, double& value)
{
    wchar_t text[64] = {};
    GetPrivateProfileStringW(section, key, L"", text, 64, path);
    if (text[0] == L'\0')
        return false;
    wchar_t* end = nullptr;
    errno = 0;
    const double parsed = std::wcstod(text, &end);
    if (errno != 0 || end == text || *end != L'\0' || !std::isfinite(parsed))
        return false;
    value = parsed;
    return true;
}

void normalize_ntp_filter_settings(NtpFilterSettings& settings) noexcept
{
    settings.history_samples = std::clamp(settings.history_samples, NTP_HISTORY_MIN, NTP_HISTORY_MAX);
    settings.jitter_window_samples = std::clamp(settings.jitter_window_samples, 2,
                                                static_cast<int>(NTP_JITTER_WINDOW_MAX));
    settings.delta_average_trim_count = std::clamp(settings.delta_average_trim_count, 0, NTP_TRIM_MAX);
    settings.delta_average_trim_count = std::min(settings.delta_average_trim_count,
                                                 (settings.history_samples - 1) / 2);
    settings.delta_average_trim_min_samples = std::clamp(settings.delta_average_trim_min_samples,
                                                          1, settings.history_samples);
    if (settings.delta_average_trim_count > 0)
        settings.delta_average_trim_min_samples = std::max(settings.delta_average_trim_min_samples,
                                                            2 * settings.delta_average_trim_count + 1);
    auto normalize_delay = [](NtpDelayFilterSettings& gate)
    {
        gate.window_samples = std::clamp(gate.window_samples, 2, NTP_DELAY_FILTER_WINDOW_MAX);
        gate.warmup_samples = std::clamp(gate.warmup_samples, 0, gate.window_samples - 1);
        if (!std::isfinite(gate.early_limit_ms))
            gate.early_limit_ms = 0.0;
        if (!std::isfinite(gate.minimum_limit_ms))
            gate.minimum_limit_ms = 0.0;
        if (!std::isfinite(gate.median_multiplier))
            gate.median_multiplier = 1.0;
        gate.early_limit_ms = std::clamp(gate.early_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
        gate.minimum_limit_ms = std::clamp(gate.minimum_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
        gate.median_multiplier = std::clamp(gate.median_multiplier,
                                            NTP_FILTER_MULTIPLIER_MIN, NTP_FILTER_MULTIPLIER_MAX);
    };
    normalize_delay(settings.display_delay);
    normalize_delay(settings.sync_delay);
    NtpOffsetFilterSettings& offset = settings.offset;
    offset.window_samples = std::clamp(offset.window_samples, 2, NTP_OFFSET_FILTER_WINDOW_MAX);
    offset.warmup_samples = std::clamp(offset.warmup_samples, 1, offset.window_samples - 1);
    if (!std::isfinite(offset.early_limit_ms))
        offset.early_limit_ms = 0.0;
    if (!std::isfinite(offset.minimum_limit_ms))
        offset.minimum_limit_ms = 0.0;
    if (!std::isfinite(offset.mad_multiplier))
        offset.mad_multiplier = 1.0;
    offset.early_limit_ms = std::clamp(offset.early_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    offset.minimum_limit_ms = std::clamp(offset.minimum_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    offset.mad_multiplier = std::clamp(offset.mad_multiplier,
                                       NTP_FILTER_MULTIPLIER_MIN, NTP_FILTER_MULTIPLIER_MAX);
    settings.sync_min_interval_ms = std::clamp(settings.sync_min_interval_ms,
                                               NTP_SYNC_INTERVAL_MIN_MS, NTP_SYNC_INTERVAL_MAX_MS);
    settings.query_timeout_ms = std::clamp(settings.query_timeout_ms,
                                           NTP_QUERY_TIMEOUT_MIN_MS, NTP_QUERY_TIMEOUT_MAX_MS);
    const NtpConsensusSettings consensus_defaults;
    settings.consensus.min_sources = std::clamp(settings.consensus.min_sources, 2, NTP_CONSENSUS_MAX_SOURCES);
    if (!std::isfinite(settings.consensus.stratum_allowance_ms))
        settings.consensus.stratum_allowance_ms = consensus_defaults.stratum_allowance_ms;
    settings.consensus.stratum_allowance_ms =
        std::clamp(settings.consensus.stratum_allowance_ms, 0.0, 1000.0);
    if (!std::isfinite(settings.consensus.min_lambda_ms))
        settings.consensus.min_lambda_ms = consensus_defaults.min_lambda_ms;
    settings.consensus.min_lambda_ms = std::clamp(settings.consensus.min_lambda_ms, 0.0, 100.0);
    if (!std::isfinite(settings.consensus.max_lambda_ms))
        settings.consensus.max_lambda_ms = consensus_defaults.max_lambda_ms;
    settings.consensus.max_lambda_ms = std::clamp(settings.consensus.max_lambda_ms,
                                                  settings.consensus.min_lambda_ms, 100000.0);
}

void load_ntp_filter_settings(const wchar_t* path)
{
    NtpFilterSettings settings;
    auto read_int = [&](const wchar_t* key, int fallback, int minimum, int maximum)
    {
        const int stored = static_cast<int>(GetPrivateProfileIntW(L"NtpFilters", key, fallback, path));
        return std::clamp(stored, minimum, maximum);
    };
    auto read_double = [&](const wchar_t* key, double fallback, double minimum, double maximum)
    {
        double stored = 0.0;
        if (!read_ini_double(L"NtpFilters", key, path, stored))
            return fallback;
        return std::clamp(stored, minimum, maximum);
    };
    const NtpFilterSettings defaults;
    settings.history_samples = read_int(L"HistorySamples", defaults.history_samples, NTP_HISTORY_MIN, NTP_HISTORY_MAX);
    settings.jitter_window_samples = read_int(L"JitterWindowSamples", defaults.jitter_window_samples,
                                               2, static_cast<int>(NTP_JITTER_WINDOW_MAX));
    settings.delta_average_trim_count = read_int(L"DeltaAverageTrimCount", defaults.delta_average_trim_count,
                                                  0, NTP_TRIM_MAX);
    settings.delta_average_trim_min_samples = read_int(L"DeltaAverageTrimMinSamples",
                                                        defaults.delta_average_trim_min_samples,
                                                        1, NTP_HISTORY_MAX);
    settings.display_delay.window_samples = read_int(L"DelayWindowSamples",
        defaults.display_delay.window_samples, 2, NTP_DELAY_FILTER_WINDOW_MAX);
    settings.display_delay.warmup_samples = read_int(L"DelayWarmupSamples",
        defaults.display_delay.warmup_samples, 0, NTP_DELAY_FILTER_WINDOW_MAX - 1);
    settings.display_delay.early_limit_ms = read_double(L"DelayEarlyLimitMs",
        defaults.display_delay.early_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    settings.display_delay.minimum_limit_ms = read_double(L"DelayMinimumLimitMs",
        defaults.display_delay.minimum_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    settings.display_delay.median_multiplier = read_double(L"DelayMedianMultiplier",
        defaults.display_delay.median_multiplier, NTP_FILTER_MULTIPLIER_MIN, NTP_FILTER_MULTIPLIER_MAX);
    settings.offset.window_samples = read_int(L"OffsetWindowSamples",
        defaults.offset.window_samples, 2, NTP_OFFSET_FILTER_WINDOW_MAX);
    settings.offset.warmup_samples = read_int(L"OffsetWarmupSamples",
        defaults.offset.warmup_samples, 1, NTP_OFFSET_FILTER_WINDOW_MAX - 1);
    settings.offset.early_limit_ms = read_double(L"OffsetEarlyLimitMs",
        defaults.offset.early_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    settings.offset.minimum_limit_ms = read_double(L"OffsetMinimumLimitMs",
        defaults.offset.minimum_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    settings.offset.mad_multiplier = read_double(L"OffsetMadMultiplier",
        defaults.offset.mad_multiplier, NTP_FILTER_MULTIPLIER_MIN, NTP_FILTER_MULTIPLIER_MAX);
    settings.sync_delay.window_samples = read_int(L"SyncDelayWindowSamples",
        defaults.sync_delay.window_samples, 2, NTP_DELAY_FILTER_WINDOW_MAX);
    settings.sync_delay.warmup_samples = read_int(L"SyncDelayWarmupSamples",
        defaults.sync_delay.warmup_samples, 0, NTP_DELAY_FILTER_WINDOW_MAX - 1);
    settings.sync_delay.early_limit_ms = read_double(L"SyncDelayEarlyLimitMs",
        defaults.sync_delay.early_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    settings.sync_delay.minimum_limit_ms = read_double(L"SyncDelayMinimumLimitMs",
        defaults.sync_delay.minimum_limit_ms, 0.0, NTP_FILTER_LIMIT_MAX_MS);
    settings.sync_delay.median_multiplier = read_double(L"SyncDelayMedianMultiplier",
        defaults.sync_delay.median_multiplier, NTP_FILTER_MULTIPLIER_MIN, NTP_FILTER_MULTIPLIER_MAX);
    settings.sync_min_interval_ms = read_int(L"SyncMinIntervalMs", defaults.sync_min_interval_ms,
                                              NTP_SYNC_INTERVAL_MIN_MS, NTP_SYNC_INTERVAL_MAX_MS);
    settings.query_timeout_ms = read_int(L"QueryTimeoutMs", defaults.query_timeout_ms,
                                         NTP_QUERY_TIMEOUT_MIN_MS, NTP_QUERY_TIMEOUT_MAX_MS);
    settings.consensus.min_sources = read_int(L"ConsensusMinSources", defaults.consensus.min_sources,
                                              2, NTP_CONSENSUS_MAX_SOURCES);
    settings.consensus.stratum_allowance_ms = read_double(L"ConsensusStratumAllowanceMs",
        defaults.consensus.stratum_allowance_ms, 0.0, 1000.0);
    normalize_ntp_filter_settings(settings);
    store_ntp_filter_settings(settings);
}

void save_ntp_filter_settings()
{
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400))
        return;
    const NtpFilterSettings settings = ntp_filter_settings_snapshot();
    wchar_t value[64] = {};
    auto write_int = [&](const wchar_t* key, int number)
    {
        std::swprintf(value, 64, L"%d", number);
        WritePrivateProfileStringW(L"NtpFilters", key, value, path);
    };
    auto write_double = [&](const wchar_t* key, double number)
    {
        std::swprintf(value, 64, L"%.6g", number);
        WritePrivateProfileStringW(L"NtpFilters", key, value, path);
    };
    write_int(L"HistorySamples", settings.history_samples);
    write_int(L"JitterWindowSamples", settings.jitter_window_samples);
    write_int(L"DeltaAverageTrimCount", settings.delta_average_trim_count);
    write_int(L"DeltaAverageTrimMinSamples", settings.delta_average_trim_min_samples);
    write_int(L"DelayWindowSamples", settings.display_delay.window_samples);
    write_int(L"DelayWarmupSamples", settings.display_delay.warmup_samples);
    write_double(L"DelayEarlyLimitMs", settings.display_delay.early_limit_ms);
    write_double(L"DelayMinimumLimitMs", settings.display_delay.minimum_limit_ms);
    write_double(L"DelayMedianMultiplier", settings.display_delay.median_multiplier);
    write_int(L"OffsetWindowSamples", settings.offset.window_samples);
    write_int(L"OffsetWarmupSamples", settings.offset.warmup_samples);
    write_double(L"OffsetEarlyLimitMs", settings.offset.early_limit_ms);
    write_double(L"OffsetMinimumLimitMs", settings.offset.minimum_limit_ms);
    write_double(L"OffsetMadMultiplier", settings.offset.mad_multiplier);
    write_int(L"SyncDelayWindowSamples", settings.sync_delay.window_samples);
    write_int(L"SyncDelayWarmupSamples", settings.sync_delay.warmup_samples);
    write_double(L"SyncDelayEarlyLimitMs", settings.sync_delay.early_limit_ms);
    write_double(L"SyncDelayMinimumLimitMs", settings.sync_delay.minimum_limit_ms);
    write_double(L"SyncDelayMedianMultiplier", settings.sync_delay.median_multiplier);
    write_int(L"SyncMinIntervalMs", settings.sync_min_interval_ms);
    write_int(L"QueryTimeoutMs", settings.query_timeout_ms);
    write_int(L"ConsensusMinSources", settings.consensus.min_sources);
    write_double(L"ConsensusStratumAllowanceMs", settings.consensus.stratum_allowance_ms);
}

unsigned read_chart_visibility(const wchar_t* path, const wchar_t* key, unsigned series_count)
{
    const int stored = static_cast<int>(GetPrivateProfileIntW(L"ChartVisibility", key, 0, path));
    if (stored <= 0 || series_count == 0 || series_count >= 32)
        return 0;
    return static_cast<unsigned>(stored) & ((1u << series_count) - 1u);
}

void save_chart_visibility()
{
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400))
        return;
    wchar_t value[32] = {};
    auto write_mask = [&](const wchar_t* key, unsigned mask)
    {
        std::swprintf(value, 32, L"%u", mask);
        WritePrivateProfileStringW(L"ChartVisibility", key, value, path);
    };
    write_mask(L"MainHidden", g_chart_hidden.main);
#if NTP_LEO_ENABLED
    write_mask(L"ComparisonHidden", g_chart_hidden.comparison);
    write_mask(L"AccuracyHidden", g_chart_hidden.accuracy);
    write_mask(L"FrequencyHidden", g_chart_hidden.frequency);
    write_mask(L"SatelliteHidden", g_chart_hidden.satellite);
#endif
}

bool toggle_legend_at(const LegendHitbox* hits, int count, POINT point)
{
    for (int i = 0; i < count; ++i)
    {
        if (!PtInRect(&hits[i].rect, point))
            continue;
        if (hits[i].kind == 1 && hits[i].pin != nullptr)
        {
            // Freeze the axes the chart drew last frame, or release the pin.
            // A degenerate captured axis (no data yet) leaves the pin off.
            DetailAxisPin& pin = *hits[i].pin;
            if (!pin.active)
            {
                const int captured = std::min(hits[i].pin_source_count, 3);
                bool usable = captured > 0;
                for (int axis = 0; axis < captured && usable; ++axis)
                {
                    if (hits[i].pin_source[axis].ticks < 2)
                        usable = false;
                    else
                        pin.axes[axis] = hits[i].pin_source[axis];
                }
                if (usable)
                {
                    pin.axis_count = captured;
                    pin.active = true;
                }
            }
            else
            {
                pin.active = false;
            }
            return true;
        }
        if (hits[i].hidden_mask != nullptr)
        {
            *hits[i].hidden_mask ^= hits[i].bit;
            save_chart_visibility();
            return true;
        }
    }
    return false;
}

bool legend_contains(const LegendHitbox* hits, int count, POINT point)
{
    for (int i = 0; i < count; ++i)
    {
        if ((hits[i].hidden_mask != nullptr || hits[i].kind == 1) &&
            PtInRect(&hits[i].rect, point))
            return true;
    }
    return false;
}

bool load_saved_settings()
{
    migrate_legacy_config();
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400))
        return false;
    if (GetPrivateProfileIntW(L"General", L"Version", 0, path) <= 0)
        return false;

    NtpServerList loaded;
    wchar_t server[256] = {};
    GetPrivateProfileStringW(L"General", L"Server", L"__MISSING__", server, 256, path);
    bool have_primary = false;
    if (std::wcscmp(server, L"__MISSING__") == 0)
    {
        // A settings file from before multiple references existed still means
        // the default primary server when no Server key is present.
        have_primary = ntp_server_list_add(loaded, L"192.168.1.127");
    }
    else if (std::wcscmp(server, L"__EMPTY__") != 0)
    {
        have_primary = ntp_server_list_add(loaded, server);
    }
    // Treat a gap or malformed slot as the end of the list. Never compact
    // Server3 into slot 2 (and thereby give it Server3's neighbour's interval or
    // silently promote an extra reference into the clock-sync role).
    for (int i = 1; have_primary && i < NTP_MAX_SERVERS; ++i)
    {
        wchar_t extra[256] = {};
        wchar_t key[16] = {};
        std::swprintf(key, 16, L"Server%d", i + 1);
        GetPrivateProfileStringW(L"General", key, L"", extra, 256, path);
        if (extra[0] == L'\0' || !ntp_server_list_add(loaded, extra))
            break;
    }
    g_options.servers = loaded;
    g_options.servers.interval_ms[0] = 2000; // legacy default when IntervalMs is absent
    wchar_t interval_text[32] = {};
    GetPrivateProfileStringW(L"General", L"IntervalMs", L"", interval_text, 32, path);
    if (interval_text[0] != L'\0')
    {
        wchar_t* end = nullptr;
        errno = 0;
        const unsigned long parsed = std::wcstoul(interval_text, &end, 10);
        if (errno == 0 && end != interval_text && *end == L'\0' &&
            parsed >= kMinIntervalMs && parsed <= kMaxIntervalMs)
            g_options.servers.interval_ms[0] = static_cast<unsigned>(parsed);
    }
    for (int i = 1; i < std::min(g_options.servers.count, NTP_MAX_SERVERS); ++i)
    {
        wchar_t key[24] = {};
        std::swprintf(key, 24, L"Interval%dMs", i + 1);
        wchar_t extra_interval[32] = {};
        GetPrivateProfileStringW(L"General", key, L"", extra_interval, 32, path);
        wchar_t* end = nullptr;
        errno = 0;
        const unsigned long parsed = std::wcstoul(extra_interval, &end, 10);
        if (errno == 0 && end != extra_interval && *end == L'\0' &&
            parsed >= kMinIntervalMs && parsed <= kMaxIntervalMs)
            g_options.servers.interval_ms[i] = static_cast<unsigned>(parsed);
        else
            g_options.servers.interval_ms[i] = 60000;
    }
    const int auto_sync = GetPrivateProfileIntW(L"General", L"AutoSyncClock", -1, path);
    if (auto_sync == 0 || auto_sync == 1)
        g_options.sync = auto_sync == 1;
#if NTP_LEO_ENABLED
    const int gpsdo_sync = GetPrivateProfileIntW(L"General", L"UseGpsdoPulse", -1, path);
    if (gpsdo_sync == 0 || gpsdo_sync == 1)
        g_remembered_gpsdo_sync = gpsdo_sync == 1;

    g_gpsdo_filter_window.store(std::clamp(static_cast<int>(GetPrivateProfileIntW(
        L"SyncSettings", L"GpsdoFilterWindow", 15, path)), 3, kPulseFilterWindow));
    const int calibration_window = std::clamp(static_cast<int>(GetPrivateProfileIntW(
        L"SyncSettings", L"GpsdoCalibrationWindow", 15, path)), 3, kPulseFilterWindow);
    g_gpsdo_calibration_window.store(calibration_window);
    g_gpsdo_calibration_min_samples.store(std::clamp(static_cast<int>(GetPrivateProfileIntW(
        L"SyncSettings", L"GpsdoCalibrationMinSamples", 5, path)), 2, calibration_window));
#endif
    g_ntp_sync_median_samples.store(std::clamp(static_cast<int>(GetPrivateProfileIntW(
        L"SyncSettings", L"NtpMedianSamples", 3, path)), 1, 15));
#if NTP_LEO_ENABLED
    g_chart_window_seconds.store(std::clamp(static_cast<int>(GetPrivateProfileIntW(
        L"SyncSettings", L"ChartWindowSeconds", chart_window::kDefaultSeconds, path)),
        chart_window::kMinSeconds, chart_window::kMaxSeconds));
    {
        double comp_low = 0.0, comp_high = 0.0;
        const bool has_low =
            read_ini_double(L"SyncSettings", L"ComparisonAxisMinMs", path, comp_low);
        const bool has_high =
            read_ini_double(L"SyncSettings", L"ComparisonAxisMaxMs", path, comp_high);
        if (has_low && has_high &&
            comp_low >= -1000.0 && comp_low <= 1000.0 &&
            comp_high >= -1000.0 && comp_high <= 1000.0 &&
            comp_high - comp_low >= 0.001)
        {
            g_comparison_static_set = true;
            g_comparison_static_low = comp_low;
            g_comparison_static_high = comp_high;
        }
    }
    {
        wchar_t nmea_port[24] = {};
        GetPrivateProfileStringW(L"NmeaSettings", L"PortName", L"", nmea_port, 24, path);
        if (nmea_port[0] != L'\0')
            std::wcscpy(g_nmea_saved_port, nmea_port);
    }
#endif
    g_chart_hidden.main = read_chart_visibility(path, L"MainHidden", 3);
#if NTP_LEO_ENABLED
    g_chart_hidden.comparison = read_chart_visibility(path, L"ComparisonHidden", 3);
    g_chart_hidden.accuracy = read_chart_visibility(path, L"AccuracyHidden", 2);
    g_chart_hidden.frequency = read_chart_visibility(path, L"FrequencyHidden", 2);
    g_chart_hidden.satellite = read_chart_visibility(path, L"SatelliteHidden", 2);
#endif

    double value = 0.0;
    if (read_ini_double(L"SyncSettings", L"TargetOffsetMs", path, value))
        g_sync_target_offset_ms.store(std::clamp(value, -1000.0, 1000.0));
#if NTP_LEO_ENABLED
    if (read_ini_double(L"SyncSettings", L"GpsdoDeadbandMs", path, value))
        g_gpsdo_steering_deadband_ms.store(std::clamp(value, 0.0, 100.0));
    if (read_ini_double(L"SyncSettings", L"GpsdoStepThresholdMs", path, value))
        g_gpsdo_step_threshold_ms.store(std::clamp(value, 1.0, 1000.0));
    if (read_ini_double(L"SyncSettings", L"GpsdoPulseFreshMs", path, value))
        g_gpsdo_pulse_fresh_ms.store(std::clamp(value, 100.0, 60000.0));
#endif
    if (read_ini_double(L"SyncSettings", L"NtpSyncDeadbandMs", path, value))
        g_ntp_sync_deadband_ms.store(std::clamp(value, 0.0, 100.0));
#if NTP_LEO_ENABLED
    if (read_ini_double(L"SyncSettings", L"ManualPulseLatencyMs", path, value))
        g_pulse_manual_latency_ms.store(std::clamp(value, 0.0, 50.0));
    g_gpsdo_rate_steering.store(GetPrivateProfileIntW(
        L"SyncSettings", L"RateSteering", 1, path) != 0);
    if (read_ini_double(L"SyncSettings", L"RateTimeConstantSec", path, value))
        g_rate_time_constant_s.store(std::clamp(value, 10.0, 600.0));
    if (read_ini_double(L"SyncSettings", L"RateMaxSlewPpm", path, value))
        g_rate_max_adjustment_ppm.store(std::clamp(value, 1.0, 1000.0));
    g_pulse_auto_calibrate.store(GetPrivateProfileIntW(
        L"SyncSettings", L"AutoCalibratePulseLatency", 1, path) != 0);
    if (!g_pulse_auto_calibrate.load())
    {
        g_gpsdo_pulse_latency_ms.store(g_pulse_manual_latency_ms.load());
        g_gpsdo_pulse_latency_valid.store(true);
    }
#endif
    load_ntp_filter_settings(path);
    return true;
}

void save_sync_settings()
{
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400))
        return;
    WritePrivateProfileStringW(L"General", L"Version", L"1", path);
    wchar_t value[64] = {};
    auto write_double = [&](const wchar_t* key, double number)
    {
        std::swprintf(value, 64, L"%.6g", number);
        WritePrivateProfileStringW(L"SyncSettings", key, value, path);
    };
    write_double(L"TargetOffsetMs", g_sync_target_offset_ms.load());
    write_double(L"NtpSyncDeadbandMs", g_ntp_sync_deadband_ms.load());
    std::swprintf(value, 64, L"%d", g_ntp_sync_median_samples.load());
    WritePrivateProfileStringW(L"SyncSettings", L"NtpMedianSamples", value, path);
#if NTP_LEO_ENABLED
    write_double(L"GpsdoDeadbandMs", g_gpsdo_steering_deadband_ms.load());
    write_double(L"GpsdoStepThresholdMs", g_gpsdo_step_threshold_ms.load());
    write_double(L"GpsdoPulseFreshMs", g_gpsdo_pulse_fresh_ms.load());
    write_double(L"ManualPulseLatencyMs", g_pulse_manual_latency_ms.load());
    std::swprintf(value, 64, L"%d", g_gpsdo_filter_window.load());
    WritePrivateProfileStringW(L"SyncSettings", L"GpsdoFilterWindow", value, path);
    std::swprintf(value, 64, L"%d", g_gpsdo_calibration_window.load());
    WritePrivateProfileStringW(L"SyncSettings", L"GpsdoCalibrationWindow", value, path);
    std::swprintf(value, 64, L"%d", g_gpsdo_calibration_min_samples.load());
    WritePrivateProfileStringW(L"SyncSettings", L"GpsdoCalibrationMinSamples", value, path);
    std::swprintf(value, 64, L"%d", g_chart_window_seconds.load());
    WritePrivateProfileStringW(L"SyncSettings", L"ChartWindowSeconds", value, path);
    if (g_comparison_static_set)
    {
        std::swprintf(value, 64, L"%.3f", g_comparison_static_low);
        WritePrivateProfileStringW(L"SyncSettings", L"ComparisonAxisMinMs", value, path);
        std::swprintf(value, 64, L"%.3f", g_comparison_static_high);
        WritePrivateProfileStringW(L"SyncSettings", L"ComparisonAxisMaxMs", value, path);
    }
    else
    {
        WritePrivateProfileStringW(L"SyncSettings", L"ComparisonAxisMinMs", nullptr, path);
        WritePrivateProfileStringW(L"SyncSettings", L"ComparisonAxisMaxMs", nullptr, path);
    }
    WritePrivateProfileStringW(L"SyncSettings", L"AutoCalibratePulseLatency",
        g_pulse_auto_calibrate.load() ? L"1" : L"0", path);
    WritePrivateProfileStringW(L"SyncSettings", L"RateSteering",
        g_gpsdo_rate_steering.load() ? L"1" : L"0", path);
    write_double(L"RateTimeConstantSec", g_rate_time_constant_s.load());
    write_double(L"RateMaxSlewPpm", g_rate_max_adjustment_ppm.load());
#endif
}

void trim_spaces(wchar_t* text);
bool read_interval(HWND edit, unsigned& interval_ms);

bool capture_primary_server_from_edit()
{
    if (g_server_edit == nullptr || g_server_list.count > 1)
        return true; // Multi-reference sets are edited in Settings > NTP servers.
    wchar_t server[256] = {};
    GetWindowTextW(g_server_edit, server, 256);
    trim_spaces(server);
    if (server[0] == L'\0')
    {
        g_server_list.count = 0;
        g_server_list.servers[0][0] = L'\0';
        return true;
    }
    NtpServerList single;
    if (!ntp_server_list_add(single, server))
        return false;
    std::wcscpy(g_server_list.servers[0], single.servers[0]);
    g_server_list.count = 1;
    return true;
}

void save_general_settings_from_controls()
{
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400) || g_server_edit == nullptr || g_interval_edit == nullptr)
        return;
    const bool save_server_settings = !g_cli_override_server_settings;
    if (save_server_settings)
    {
        if (!capture_primary_server_from_edit())
            return;
        unsigned primary_interval = g_server_list.interval_ms[0];
        if (read_interval(g_interval_edit, primary_interval))
            g_server_list.interval_ms[0] = primary_interval;
    }
    const int auto_sync = g_sync_check != nullptr &&
        SendMessageW(g_sync_check, BM_GETCHECK, 0, 0) == BST_CHECKED ? 1 : 0;
    WritePrivateProfileStringW(L"General", L"Version", L"1", path);
    if (save_server_settings)
    {
        WritePrivateProfileStringW(L"General", L"Server",
            g_server_list.count > 0 ? g_server_list.servers[0] : L"__EMPTY__", path);
        for (int i = 1; i < NTP_MAX_SERVERS; ++i)
        {
            wchar_t key[16] = {};
            std::swprintf(key, 16, L"Server%d", i + 1);
            WritePrivateProfileStringW(L"General", key,
                i < g_server_list.count ? g_server_list.servers[i] : L"", path);
        }
        wchar_t interval_text[32] = {};
        std::swprintf(interval_text, 32, L"%u", g_server_list.interval_ms[0]);
        WritePrivateProfileStringW(L"General", L"IntervalMs", interval_text, path);
        for (int i = 1; i < NTP_MAX_SERVERS; ++i)
        {
            wchar_t key[24] = {};
            wchar_t value[32] = {};
            std::swprintf(key, 24, L"Interval%dMs", i + 1);
            if (i < g_server_list.count)
                std::swprintf(value, 32, L"%u", g_server_list.interval_ms[i]);
            WritePrivateProfileStringW(L"General", key, i < g_server_list.count ? value : L"", path);
        }
    }
    WritePrivateProfileStringW(L"General", L"AutoSyncClock", auto_sync ? L"1" : L"0", path);
#if NTP_LEO_ENABLED
    WritePrivateProfileStringW(L"General", L"UseGpsdoPulse",
        g_remembered_gpsdo_sync ? L"1" : L"0", path);
#endif
}

void clear_reference_runtime()
{
    for (int i = 0; i < NTP_MAX_SERVERS; ++i)
    {
        g_reference_runtime[i] = ReferenceRuntime{};
        g_reference_delay_filters[i] = ReferenceDelayFilter{};
    }
    g_reference_count_for_run = 0;
    reset_consensus_state();
}

bool reference_delay_accepts(int index, double delay_ms)
{
    if (index < 0 || index >= NTP_MAX_SERVERS || !std::isfinite(delay_ms))
        return false;
    const NtpDelayFilterSettings gate = ntp_filter_settings_snapshot().display_delay;
    const int window = std::clamp(gate.window_samples, 2, NTP_DELAY_FILTER_WINDOW_MAX);
    ReferenceDelayFilter& filter = g_reference_delay_filters[index];
    push_window_sample(filter.delays, filter.count, delay_ms, window);
    // Shared with the worker's consensus slot gate so a reply the dialog shows
    // as accepted always counts as a consensus vote, and vice versa.
    return ntp_reference_delay_passes_filter(filter.delays, filter.count, gate);
}

void record_reference_result(int index, const NtpQueryResult& result, bool accepted)
{
    if (index < 0 || index >= NTP_MAX_SERVERS)
        return;
    ReferenceRuntime& runtime = g_reference_runtime[index];
    runtime.has_attempt = true;
    ++runtime.polls;
    runtime.status = result.status;
    runtime.current_usable = result.status == NtpQueryStatus::Ok && accepted;
    if (runtime.current_usable)
    {
        runtime.has_usable = true;
        runtime.offset_ms = result.sample.offset_ms;
        runtime.delay_ms = result.sample.delay_ms;
        runtime.delta_ms = result.sample.delta_ms;
    }
    if (g_ntp_servers_hwnd != nullptr && IsWindow(g_ntp_servers_hwnd))
        InvalidateRect(g_ntp_servers_hwnd, nullptr, FALSE);
}

// A consensus clock correction can be attempted on behalf of any reference,
// so a failed correction is reported for whichever result carried it.
bool report_sync_failure(const ResultMessage* message)
{
    if (!message->sync_attempted || message->sync_ok)
        return false;
    wchar_t detail[160] = {};
    if (message->sync_error == ERROR_PRIVILEGE_NOT_HELD)
    {
        set_status(L"Admin rights needed", kColorError);
        std::swprintf(detail, 160, L"Clock sync denied. Run elevated or clear Auto-sync (error %lu).",
                      static_cast<unsigned long>(message->sync_error));
    }
    else
    {
        set_status(L"Clock set failed", kColorError);
        std::swprintf(detail, 160, L"SetSystemTime failed (Windows error %lu).",
                      static_cast<unsigned long>(message->sync_error));
    }
    set_detail(detail);
    return true;
}

void handle_result(HWND hwnd, const ResultMessage* message)
{
    if (!generation_is_current(message->generation))
        return;
    if (message->server_index < 0 || message->server_index >= NTP_MAX_SERVERS)
        return;
    const NtpQueryResult& result = message->query;
    const int server_index = message->server_index;
    const bool sync_failed = report_sync_failure(message);
    if (server_index != 0)
    {
        // Extra servers are independent comparison references. They use the
        // same delay gate, feed the consensus, but never update the main
        // chart or pulse calibration on their own.
        const bool accepted = result.status == NtpQueryStatus::Ok &&
            reference_delay_accepts(server_index, result.sample.delay_ms);
        record_reference_result(server_index, result, accepted);
        return;
    }
    if (result.status == NtpQueryStatus::Ok)
    {
        const HistoryResult history_result = append_history(result.sample);
        const bool accepted = history_result == HistoryResult::Accepted;
        record_reference_result(server_index, result, accepted);
#if NTP_LEO_ENABLED
        update_gpsdo_pulse_calibration(result.sample);
#endif
        if (accepted)
        {
            const ChartPoint& shown = g_history.back();
            set_metric(g_delay_value, shown.delay_ms);
            set_metric(g_offset_value, shown.offset_ms);
            set_metric(g_jitter_value, shown.jitter);
            set_metric(g_delta_value, shown.delta);
        }
        InvalidateRect(hwnd, &g_chart_rect, FALSE);
        if (sync_failed)
            return; // report_sync_failure already set status and detail.
        const ConsensusUiSnapshot consensus = read_consensus_state();
        wchar_t detail[160] = {};
        if (consensus.sync_enabled && consensus.evaluated &&
            consensus.status == NtpConsensusStatus::NoConsensus)
        {
            // RFC 5905 behavior: with the fresh references in disagreement no
            // correction is applied, so say so explicitly instead of OK.
            set_status(L"No consensus", kColorWait);
            std::swprintf(detail, 160,
                          L"Stratum %u  |  RTT %.3f ms  |  references disagree - clock not synced (%d of %d fresh agree, need %d)",
                          result.sample.stratum, result.sample.rtt_ms, consensus.truechimer_count,
                          consensus.source_count, consensus.majority_needed);
        }
        else
        {
            set_status(L"OK", kColorOk);
            if (history_result == HistoryResult::OffsetRejected)
                std::swprintf(detail, 160, L"Stratum %u  |  RTT %.3f ms  |  clock-step outlier ignored",
                              result.sample.stratum, result.sample.rtt_ms);
            else if (history_result == HistoryResult::DelayRejected)
                std::swprintf(detail, 160, L"Stratum %u  |  RTT %.3f ms  |  delayed reply ignored",
                              result.sample.stratum, result.sample.rtt_ms);
            else if (message->sync_attempted && message->sync_ok)
            {
                if (consensus.sync_enabled && consensus.status == NtpConsensusStatus::Ok)
                    std::swprintf(detail, 160, L"Stratum %u  |  RTT %.3f ms  |  clock synced (consensus)",
                                  result.sample.stratum, result.sample.rtt_ms);
                else
                    std::swprintf(detail, 160, L"Stratum %u  |  RTT %.3f ms  |  clock synced",
                                  result.sample.stratum, result.sample.rtt_ms);
            }
            else if (consensus.sync_enabled && consensus.evaluated &&
                     consensus.status == NtpConsensusStatus::InsufficientSources &&
                     consensus.source_count < consensus.min_sources &&
                     g_server_list.count >= consensus.min_sources)
            {
                // The user configured enough references, but not all of them
                // currently have a fresh usable sample.
                std::swprintf(detail, 160,
                              L"Stratum %u  |  RTT %.3f ms  |  consensus standby (%d of %d references fresh)",
                              result.sample.stratum, result.sample.rtt_ms, consensus.source_count,
                              consensus.min_sources);
            }
            else
                std::swprintf(detail, 160, L"Stratum %u  |  RTT %.3f ms  |  monitoring",
                              result.sample.stratum, result.sample.rtt_ms);
        }
        set_detail(detail);
    }
    else if (result.status != NtpQueryStatus::Cancelled)
    {
        record_reference_result(server_index, result, false);
        set_status(ntp_status_text(result.status), kColorError);
        set_detail(result.detail[0] != L'\0' ? result.detail : L"NTP query failed.");
    }
}

void trim_spaces(wchar_t* text)
{
    wchar_t* start = text;
    while (*start == L' ' || *start == L'\t' || *start == L'\r' || *start == L'\n')
        ++start;
    if (start != text)
        std::memmove(text, start, (std::wcslen(start) + 1) * sizeof(wchar_t));
    size_t length = std::wcslen(text);
    while (length > 0 && (text[length - 1] == L' ' || text[length - 1] == L'\t' ||
                          text[length - 1] == L'\r' || text[length - 1] == L'\n'))
        text[--length] = L'\0';
}

bool read_interval(HWND edit, unsigned& interval_ms)
{
    wchar_t text[32] = {};
    GetWindowTextW(edit, text, 32);
    trim_spaces(text);
    if (text[0] == L'\0')
        return false;
    wchar_t* end = nullptr;
    errno = 0;
    const unsigned long value = std::wcstoul(text, &end, 10);
    if (errno != 0 || end == text || *end != L'\0' || value < kMinIntervalMs || value > kMaxIntervalMs)
        return false;
    interval_ms = static_cast<unsigned>(value);
    return true;
}

#if NTP_LEO_ENABLED
void append_text(wchar_t* buffer, size_t capacity, const wchar_t* suffix)
{
    if (buffer == nullptr || capacity == 0 || suffix == nullptr)
        return;
    const size_t used = std::wcslen(buffer);
    if (used >= capacity - 1)
        return;
    std::wcsncpy(buffer + used, suffix, capacity - used - 1);
    buffer[capacity - 1] = L'\0';
}

void format_utc_stamp(int64_t unix_ns, wchar_t* buffer, size_t capacity)
{
    if (buffer == nullptr || capacity == 0)
        return;
    buffer[0] = L'\0';
    int64_t seconds = unix_ns / 1000000000LL;
    int64_t nanos = unix_ns % 1000000000LL;
    if (nanos < 0)
    {
        nanos += 1000000000LL;
        --seconds;
    }
    const int64_t ticks = (seconds + 11644473600LL) * 10000000LL + nanos / 100LL;
    if (ticks < 0)
    {
        std::wcscpy(buffer, L"unknown");
        return;
    }
    FILETIME file_time{};
    file_time.dwLowDateTime = static_cast<DWORD>(static_cast<uint64_t>(ticks) & 0xffffffffULL);
    file_time.dwHighDateTime = static_cast<DWORD>(static_cast<uint64_t>(ticks) >> 32);
    SYSTEMTIME utc{};
    if (!FileTimeToSystemTime(&file_time, &utc))
    {
        std::wcscpy(buffer, L"unknown");
        return;
    }
    std::swprintf(buffer, capacity, L"%02u-%02u %02u:%02u:%02u.%03u",
                  utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond, utc.wMilliseconds);
}


uint64_t unix_ns_to_filetime(int64_t unix_ns)
{
    int64_t seconds = unix_ns / 1000000000LL;
    int64_t nanos = unix_ns % 1000000000LL;
    if (nanos < 0)
    {
        nanos += 1000000000LL;
        --seconds;
    }
    const int64_t ticks = (seconds + 11644473600LL) * 10000000LL + nanos / 100LL;
    return ticks > 0 ? static_cast<uint64_t>(ticks) : 0;
}

void format_output_rate(const GpsDoState& state, wchar_t* buffer, size_t capacity)
{
    if (!state.output_enabled)
        std::wcscpy(buffer, L"output off");
    else if (state.output_hz >= 1000000U)
        std::swprintf(buffer, capacity, L"%.3f MHz", static_cast<double>(state.output_hz) / 1000000.0);
    else
        std::swprintf(buffer, capacity, L"%u Hz", state.output_hz);
}


bool gpsdo_pulse_is_fresh(const GpsDoState& state)
{
    const uint64_t now_filetime = ntp_now_utc_filetime();
    const double fresh_ms = std::clamp(g_gpsdo_pulse_fresh_ms.load(), 100.0, 60000.0);
    const uint64_t fresh_ticks = static_cast<uint64_t>(fresh_ms * 10000.0);
    return state.pulse.valid && state.pulse.utc_valid && state.pulse.received_filetime != 0 &&
           now_filetime >= state.pulse.received_filetime &&
           now_filetime - state.pulse.received_filetime < fresh_ticks;
}

void set_metrics_mode(bool ntp_mode)
{
    SetWindowTextW(g_metrics_title, ntp_mode ? L"Metrics [ms]" : L"GPSDO timing");
    SetWindowTextW(g_delay_label, ntp_mode ? L"Delay:" : L"Pulse offset [ms]:");
    SetWindowTextW(g_offset_label, ntp_mode ? L"Offset:" : L"Time acc [ns]:");
    SetWindowTextW(g_jitter_label, ntp_mode ? L"Jitter:" : L"Freq acc [ppb]:");
    SetWindowTextW(g_delta_label, ntp_mode ? L"Delta:" : L"Pulse qErr [ns]:");
}

void update_gpsdo_only_metrics()
{
    if (g_ntp_enabled_for_run)
        return;
    const GpsDoState& state = g_gpsdo_state;
    set_metric(g_delay_value, g_gpsdo_pulse_offset_valid ? g_gpsdo_pulse_offset_ms : 0.0);
    set_metric(g_offset_value, (state.utc_valid && state.time_acc_ns != 0xffffffffU)
                                  ? static_cast<double>(state.time_acc_ns) : 0.0);
    set_metric(g_jitter_value, (state.has_clock && state.clock_freq_acc_psps != 0xffffffffU)
                                   ? static_cast<double>(state.clock_freq_acc_psps) / 1000.0 : 0.0);
    set_metric(g_delta_value, (state.pulse.valid && state.pulse.utc_valid && state.pulse.qerr_valid)
                                  ? static_cast<double>(state.pulse.qerr_ps) / 1000.0 : 0.0);
}

void update_gpsdo_only_status()
{
    if (g_ntp_enabled_for_run || !g_running)
        return;
    const GpsDoState& state = g_gpsdo_state;
    if (!g_gpsdo_connected)
    {
        set_status(L"GPSDO missing", kColorError);
        set_detail(state.message[0] != L'\0' ? state.message : L"Waiting for the USB GPSDO.");
        return;
    }
    if (g_gpsdo_sync_attempted && !g_gpsdo_sync_ok)
    {
        if (g_gpsdo_sync_error == ERROR_PRIVILEGE_NOT_HELD)
        {
            set_status(L"Admin rights needed", kColorError);
            set_detail(L"Clock sync denied. Run elevated, or clear Auto-sync clock.");
        }
        else
        {
            set_status(L"Clock set failed", kColorError);
            wchar_t detail[160] = {};
            std::swprintf(detail, 160, L"Clock steering failed (Windows error %lu).",
                          static_cast<unsigned long>(g_gpsdo_sync_error));
            set_detail(detail);
        }
        return;
    }
    if (!state.fix_ok || !state.utc_valid)
    {
        set_status(L"Waiting for GPS", kColorWait);
        set_detail(L"Waiting for a valid GPS time solution.");
        return;
    }
    if (g_gpsdo_sync_attempted && g_gpsdo_sync_ok && gpsdo_pulse_is_fresh(state))
    {
        set_status(L"OK", kColorOk);
        if (g_clock_rate_active.load(std::memory_order_acquire))
        {
            wchar_t detail[160] = {};
            std::swprintf(detail, 160, L"Clock rate steering: %+.2f ppm from GPSDO pulse.",
                          g_clock_rate_ppm.load(std::memory_order_acquire));
            set_detail(detail);
        }
        else
        {
            set_detail(L"Clock synced from GPSDO time pulse (USB).");
        }
        return;
    }
    set_status(L"Waiting...", kColorWait);
    set_detail(L"GPSDO-only run: waiting for a valid time pulse.");
}

void update_gpsdo_text()
{
    wchar_t title[360] = {};
    wchar_t detail[520] = {};
    COLORREF color = kColorMuted;
    const GpsDoState& state = g_gpsdo_state;

    if (!g_gpsdo_connected)
    {
        std::wcscpy(title, L"GPSDO: searching for Leo Bodnar Mini GPS...");
        if (state.message[0] != L'\0')
            std::swprintf(detail, 520, L"USB GPSDO: %ls (retrying)", state.message);
        else
            std::wcscpy(detail, L"USB GPS time pulse support: waiting for a Leo Bodnar Mini GPS Reference Clock.");
        color = kColorWait;
    }
    else
    {
        wchar_t output[48] = {};
        wchar_t suffix[128] = {};
        format_output_rate(state, output, 48);
        if (state.product[0] != L'\0')
            std::swprintf(title, 360, L"GPSDO: %ls", state.product);
        else
            std::wcscpy(title, L"GPSDO: Leo Bodnar Mini");
        if (state.serial[0] != L'\0')
        {
            std::swprintf(suffix, 128, L" [%ls]", state.serial);
            append_text(title, 360, suffix);
        }
        append_text(title, 360, state.pll_locked ? L" | PLL lock" : L" | PLL unlocked");
        if (state.fix_ok)
        {
            std::swprintf(suffix, 128, L" | %ls, %u sats", gpsdo_fix_text(state.fix_type),
                          static_cast<unsigned>(state.satellites));
            append_text(title, 360, suffix);
        }
        else
        {
            append_text(title, 360, L" | waiting for GPS fix");
        }
        append_text(title, 360, L" | ");
        append_text(title, 360, output);
        color = (state.pll_locked && state.fix_ok) ? kColorOk : kColorWait;

        const bool pulse_fresh = gpsdo_pulse_is_fresh(state);
        if (pulse_fresh)
        {
            wchar_t stamp[48] = {};
            format_utc_stamp(state.pulse.utc_unix_ns, stamp, 48);
            std::swprintf(detail, 520, L"Next pulse %ls UTC", stamp);
            if (state.pulse.qerr_valid)
            {
                std::swprintf(suffix, 128, L" | qErr %.1f ns",
                              static_cast<double>(state.pulse.qerr_ps) / 1000.0);
                append_text(detail, 520, suffix);
            }
        }
        else if (state.utc_valid)
        {
            wchar_t stamp[48] = {};
            format_utc_stamp(state.utc_unix_ns, stamp, 48);
            std::swprintf(detail, 520, L"GPS UTC %ls", stamp);
        }
        else
        {
            std::wcscpy(detail, L"GPS time: waiting for a valid UTC solution");
        }
        if (state.utc_valid)
        {
            std::swprintf(suffix, 128, L" | tAcc %u ns", state.time_acc_ns);
            append_text(detail, 520, suffix);
        }
        if (state.firmware_raw != 0)
        {
            std::swprintf(suffix, 128, L" | fw %X.%02X", (state.firmware_raw >> 8) & 0xffU,
                          state.firmware_raw & 0xffU);
            append_text(detail, 520, suffix);
        }
        if (g_gpsdo_clock_sync.load(std::memory_order_acquire))
        {
            append_text(detail, 520, L" | ");
            if (g_gpsdo_sync_attempted && !g_gpsdo_sync_ok)
            {
                if (g_gpsdo_sync_error == ERROR_PRIVILEGE_NOT_HELD)
                    append_text(detail, 520, L"clock: admin rights needed");
                else
                {
                    std::swprintf(suffix, 128, L"clock: set failed (%lu)",
                                  static_cast<unsigned long>(g_gpsdo_sync_error));
                    append_text(detail, 520, suffix);
                }
            }
            else if (g_gpsdo_sync_attempted && g_gpsdo_sync_ok && pulse_fresh)
            {
                if (g_clock_rate_active.load(std::memory_order_acquire))
                {
                    std::swprintf(suffix, 128, L"clock: rate %+.2f ppm",
                                  g_clock_rate_ppm.load(std::memory_order_acquire));
                    append_text(detail, 520, suffix);
                }
                else
                {
                    append_text(detail, 520, L"clock synced from pulse");
                }
            }
            else
            {
                append_text(detail, 520, L"clock: waiting for GPS pulse");
            }
        }
    }
    g_gps_color = color;
    if (g_gps_title != nullptr)
    {
        SetWindowTextW(g_gps_title, title);
        InvalidateRect(g_gps_title, nullptr, TRUE);
    }
    if (g_gps_detail != nullptr)
        SetWindowTextW(g_gps_detail, detail);
}

void reset_gpsdo_pulse_filter()
{
    g_gpsdo_pulse_raw_count = 0;
    g_gpsdo_pulse_raw_next = 0;
    g_gpsdo_pulse_raw_offset_ms = 0.0;
    g_gpsdo_pulse_offset_ms = 0.0;
    g_gpsdo_pulse_offset_valid = false;
}

void update_leo_menu_item(bool visible)
{
    if (g_hwnd == nullptr)
        return;
    HMENU main_menu = GetMenu(g_hwnd);
    if (main_menu == nullptr)
        return;
    HMENU settings = GetSubMenu(main_menu, 0);
    if (settings == nullptr)
        return;
    const bool present = GetMenuState(settings, IDM_DEVICE_SETTINGS, MF_BYCOMMAND) !=
        static_cast<UINT>(-1);
    if (visible && !present)
        AppendMenuW(settings, MF_STRING, IDM_DEVICE_SETTINGS, L"&GPSDO device settings...");
    else if (!visible && present)
        DeleteMenu(settings, IDM_DEVICE_SETTINGS, MF_BYCOMMAND);
    else
        return;
    DrawMenuBar(g_hwnd);
}

// Leo Bodnar Mini UI is shown only while the device is actually connected.
// Without a device there is no panel, no GPS/NMEA stats buttons and no
// 'GPSDO device settings...' menu item.
void update_leo_ui_visibility()
{
    const bool visible = g_gpsdo_connected;
    const int command = visible ? SW_SHOW : SW_HIDE;
    HWND controls[] = { g_gps_title, g_gps_detail, g_gps_sync_check,
                        g_gps_details_button, g_nmea_details_button };
    for (HWND control : controls)
    {
        if (control != nullptr)
            ShowWindow(control, command);
    }
    update_leo_menu_item(visible);
    if (g_hwnd != nullptr)
    {
        layout_controls(g_hwnd);
        InvalidateRect(g_hwnd, nullptr, FALSE);
    }
}

void handle_gpsdo_message(HWND, const GpsDoUiMessage* message)
{
    if (message == nullptr)
        return;
    const bool was_connected = g_gpsdo_connected;
    g_gpsdo_state = message->state;
    g_gpsdo_connected = message->state.connected;
    const bool clock_step = message->clock_attempted && message->clock_ok && message->clock_stepped;
    if ((message->events & (GPSDO_EVENT_CONNECTED | GPSDO_EVENT_DISCONNECTED)) != 0 || clock_step)
        reset_gpsdo_pulse_filter();
    if (g_gpsdo_connected && g_gpsdo_state.serial[0] != L'\0' &&
        std::wcscmp(g_gpsdo_calibration_serial, g_gpsdo_state.serial) != 0)
    {
        std::wcsncpy(g_gpsdo_calibration_serial, g_gpsdo_state.serial, 47);
        g_gpsdo_calibration_serial[47] = L'\0';
        load_gpsdo_pulse_calibration();
        apply_pulse_latency_to_history();
    }
    if (message->clock_attempted)
    {
        g_gpsdo_sync_attempted = true;
        g_gpsdo_sync_ok = message->clock_ok;
        g_gpsdo_sync_error = message->clock_error;
    }
    const GpsDoState& state = g_gpsdo_state;
    if (!clock_step && (message->events & GPSDO_EVENT_PULSE) != 0 && state.pulse.valid &&
        state.pulse.utc_valid && state.pulse.received_filetime > 116444736000000000ULL &&
        gpsdo_pulse_is_fresh(state))
    {
        const long double host_ns = static_cast<long double>(
            state.pulse.received_filetime - 116444736000000000ULL) * 100.0L;
        const long double raw_value = (static_cast<long double>(state.pulse.utc_unix_ns) - host_ns) /
                                     1000000.0L;
        const double raw_ms = static_cast<double>(raw_value);
        if (std::isfinite(raw_ms))
        {
            const int pulse_window = std::clamp(g_gpsdo_filter_window.load(), 3, kPulseFilterWindow);
            g_gpsdo_pulse_raw_ring[g_gpsdo_pulse_raw_next] = raw_ms;
            g_gpsdo_pulse_raw_next = (g_gpsdo_pulse_raw_next + 1) % pulse_window;
            if (g_gpsdo_pulse_raw_count < pulse_window)
                ++g_gpsdo_pulse_raw_count;
            const double filtered = gpsdo_median_pulse_offset(
                g_gpsdo_pulse_raw_ring, g_gpsdo_pulse_raw_count);
            g_gpsdo_pulse_raw_offset_ms = filtered;
            g_gpsdo_pulse_offset_ms = filtered + (g_gpsdo_pulse_latency_valid.load()
                ? g_gpsdo_pulse_latency_ms.load() : 0.0);
            g_gpsdo_pulse_offset_valid = true;
            GpsChartPoint point;
            point.utc_filetime = unix_ns_to_filetime(state.pulse.utc_unix_ns);
            point.pulse_offset_ms = g_gpsdo_pulse_offset_ms;
            point.pulse_offset_raw_ms = filtered;
            point.t_acc_ns = (state.utc_valid && state.time_acc_ns != 0xffffffffU)
                ? static_cast<double>(state.time_acc_ns) : 0.0;
            point.freq_acc_ppb = (state.has_clock && state.clock_freq_acc_psps != 0xffffffffU)
                ? static_cast<double>(state.clock_freq_acc_psps) / 1000.0 : 0.0;
            point.clock_drift_ppb = state.has_clock ? static_cast<double>(state.clock_drift_nsps) : 0.0;
            point.pulse_qerr_ns = state.pulse.qerr_valid
                ? static_cast<double>(state.pulse.qerr_ps) / 1000.0 : 0.0;
            point.pdop = state.pdop;
            point.satellites = state.satellites;
            g_gps_history.push_back(point);
            while (g_gps_history.size() > 1 &&
                   g_gps_history.back().utc_filetime > g_gps_history.front().utc_filetime &&
                   g_gps_history.back().utc_filetime - g_gps_history.front().utc_filetime >
                       kHistoryRetentionTicks)
                g_gps_history.erase(g_gps_history.begin());
            while (g_gps_history.size() > kComparisonMaxSamples)
                g_gps_history.erase(g_gps_history.begin());
        }
    }
    if (!g_running)
    {
        const bool checked = g_gpsdo_connected && g_remembered_gpsdo_sync;
        SendMessageW(g_gps_sync_check, BM_SETCHECK, checked ? BST_CHECKED : BST_UNCHECKED, 0);
    }
    EnableWindow(g_gps_sync_check, g_gpsdo_connected && !g_running);
    update_gpsdo_text();
    if (was_connected != g_gpsdo_connected)
        update_leo_ui_visibility();
    if (!g_ntp_enabled_for_run)
    {
        update_gpsdo_only_metrics();
        update_gpsdo_only_status();
    }
    if (g_gps_details_hwnd != nullptr)
        InvalidateRect(g_gps_details_hwnd, nullptr, FALSE);
}

void gpsdo_monitor_callback(void*, const GpsDoState& state, unsigned events)
{
    GpsDoUiMessage* message = new GpsDoUiMessage();
    message->state = state;
    message->events = events;

    static uint64_t seen_generation = 0;
    static double pulse_offsets[kPulseFilterWindow] = {};
    static int pulse_count = 0;
    static int pulse_next = 0;
    static bool applied_once = false;
    const uint64_t generation = g_gpsdo_sync_generation.load(std::memory_order_acquire);
    if (generation != seen_generation ||
        (events & (GPSDO_EVENT_CONNECTED | GPSDO_EVENT_DISCONNECTED)) != 0)
    {
        seen_generation = generation;
        pulse_count = 0;
        pulse_next = 0;
        applied_once = false;
    }
    if ((events & GPSDO_EVENT_DISCONNECTED) != 0)
        clock_rate_restore_and_reset();

    static int seen_window = 0;
    const int pulse_window = std::clamp(g_gpsdo_filter_window.load(), 3, kPulseFilterWindow);
    if (pulse_window != seen_window)
    {
        seen_window = pulse_window;
        pulse_count = 0;
        pulse_next = 0;
    }

    const bool sync_active = g_gpsdo_clock_sync.load(std::memory_order_acquire);
    if ((events & GPSDO_EVENT_PULSE) != 0 && sync_active && state.connected &&
        state.fix_ok && state.utc_valid && state.pulse.valid && state.pulse.utc_valid &&
        state.pulse.received_filetime > 116444736000000000ULL && gpsdo_pulse_is_fresh(state))
    {
        const long double host_ns = static_cast<long double>(
            state.pulse.received_filetime - 116444736000000000ULL) * 100.0L;
        const long double raw_ms = (static_cast<long double>(state.pulse.utc_unix_ns) - host_ns) /
                                   1000000.0L;
        if (std::isfinite(static_cast<double>(raw_ms)))
        {
            pulse_offsets[pulse_next] = static_cast<double>(raw_ms);
            pulse_next = (pulse_next + 1) % pulse_window;
            if (pulse_count < pulse_window)
                ++pulse_count;
            if (pulse_count == pulse_window)
            {
                const double best = gpsdo_median_pulse_offset(pulse_offsets, pulse_window);
                pulse_count = 0;
                pulse_next = 0;
                const bool calibrated = g_gpsdo_pulse_latency_valid.load();
                const double correction = best + (calibrated
                    ? g_gpsdo_pulse_latency_ms.load() : 0.0) - g_sync_target_offset_ms.load();
                const double deadband = std::max(0.0, g_gpsdo_steering_deadband_ms.load());
                if (g_gpsdo_rate_steering.load(std::memory_order_acquire) &&
                    clock_rate_api_available())
                {
                    const GpsdoRateAction action = apply_gpsdo_rate_steering(correction);
                    if (action.attempted)
                    {
                        message->clock_attempted = true;
                        message->clock_ok = action.ok;
                        message->clock_error = action.error;
                        message->clock_stepped = action.stepped;
                        message->clock_rate_ppm = action.rate_ppm;
                    }
                }
                else if (!applied_once || std::fabs(correction) >= deadband)
                {
                    DWORD error = 0;
                    const bool ok = ntp_set_system_clock(correction, &error);
                    message->clock_attempted = true;
                    message->clock_ok = ok;
                    message->clock_error = error;
                    message->clock_stepped = true;
                    if (ok)
                        applied_once = true;
                }
            }
        }
    }
    if (!PostMessageW(g_hwnd, WM_APP_GPSDO, 0, reinterpret_cast<LPARAM>(message)))
        delete message;
}

void show_gps_details_window(HWND owner);
#endif

void show_sync_settings_dialog(HWND owner);
void show_ntp_servers_dialog(HWND owner);
void show_ntp_filters_dialog(HWND owner);

void toggle_running(HWND hwnd)
{
    if (!g_running)
    {
        if (!capture_primary_server_from_edit())
        {
            MessageBoxW(hwnd,
                        L"Enter a valid NTP server host name or address, without spaces.",
                        L"NTP Client", MB_OK | MB_ICONWARNING);
            SetFocus(g_server_edit);
            return;
        }
        const bool auto_sync = SendMessageW(g_sync_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
#if NTP_LEO_ENABLED
        const bool gpsdo_sync = auto_sync && g_gpsdo_connected &&
            SendMessageW(g_gps_sync_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
#endif
        const bool ntp_enabled = g_server_list.count > 0;
#if NTP_LEO_ENABLED
        if (!ntp_enabled && !gpsdo_sync)
        {
            MessageBoxW(hwnd,
                        L"Enter an NTP server, or tick both Auto-sync clock and Use GPSDO time pulse "
                        L"to run from the GPSDO alone.",
                        L"NTP Client", MB_OK | MB_ICONWARNING);
            SetFocus(g_server_edit);
            return;
        }
#else
        if (!ntp_enabled)
        {
            MessageBoxW(hwnd, L"Enter an NTP server host name or address.",
                        L"NTP Client", MB_OK | MB_ICONWARNING);
            SetFocus(g_server_edit);
            return;
        }
#endif
        unsigned interval_ms = 0;
        if (!read_interval(g_interval_edit, interval_ms))
        {
            wchar_t message[180] = {};
            std::swprintf(message, 180, L"Interval must be a whole number from %u to %u ms.",
                          kMinIntervalMs, kMaxIntervalMs);
            MessageBoxW(hwnd, message, L"NTP Client", MB_OK | MB_ICONWARNING);
            SetFocus(g_interval_edit);
            return;
        }
        g_server_list.interval_ms[0] = interval_ms;

#if NTP_LEO_ENABLED
        if (g_gpsdo_connected)
            g_remembered_gpsdo_sync = SendMessageW(g_gps_sync_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
#endif
        save_general_settings_from_controls();

        EnterCriticalSection(&g_state_cs);
        g_shared_config.servers = g_server_list;
#if NTP_LEO_ENABLED
        g_shared_config.sync = auto_sync && !gpsdo_sync;
        g_shared_config.ntp_enabled = ntp_enabled;
#else
        g_shared_config.sync = auto_sync;
#endif
        g_run_requested = true;
        g_generation.fetch_add(1, std::memory_order_acq_rel);
        LeaveCriticalSection(&g_state_cs);

        g_running = true;
        g_ntp_enabled_for_run = ntp_enabled;
        g_ui_interval_ms = interval_ms;
#if NTP_LEO_ENABLED
        g_gpsdo_sync_attempted = false;
        g_gpsdo_sync_ok = false;
        g_gpsdo_sync_error = 0;
        clock_rate_restore_and_reset();
        g_gpsdo_clock_sync.store(gpsdo_sync, std::memory_order_release);
        g_gpsdo_sync_generation.fetch_add(1, std::memory_order_acq_rel);
#endif
        g_history.clear();
#if NTP_LEO_ENABLED
        g_compare_history.clear();
        g_gps_history.clear();
#endif
        clear_reference_runtime();
        g_reference_count_for_run = ntp_enabled ? g_server_list.count : 0;
#if NTP_LEO_ENABLED
        reset_gpsdo_pulse_filter();
        set_metrics_mode(ntp_enabled);
        if (ntp_enabled)
            clear_metrics();
        else
            update_gpsdo_only_metrics();
#else
        clear_metrics();
#endif
        InvalidateRect(hwnd, &g_chart_rect, FALSE);
        set_status(L"Waiting...", kColorWait);
#if NTP_LEO_ENABLED
        if (!ntp_enabled)
            set_detail(L"GPSDO-only run: waiting for a valid GPS pulse.");
        else if (gpsdo_sync)
            set_detail(L"Waiting for NTP replies; clock sync from GPSDO time pulse.");
        else
            set_detail(L"Waiting for the first NTP reply.");
#else
        set_detail(L"Waiting for the first NTP reply.");
#endif
        SetWindowTextW(g_start_stop, L"STOP");
        EnableWindow(g_server_edit, FALSE);
        EnableWindow(g_interval_edit, FALSE);
        EnableWindow(g_sync_check, FALSE);
#if NTP_LEO_ENABLED
        EnableWindow(g_gps_sync_check, FALSE);
        update_gpsdo_text();
        if (!ntp_enabled)
        {
            update_gpsdo_only_status();
            show_gps_details_window(hwnd);
        }
#endif
        SetEvent(g_wake_event);
    }
    else
    {
        EnterCriticalSection(&g_state_cs);
        g_run_requested = false;
        g_generation.fetch_add(1, std::memory_order_acq_rel);
        LeaveCriticalSection(&g_state_cs);
        g_running = false;
#if NTP_LEO_ENABLED
        g_gpsdo_clock_sync.store(false, std::memory_order_release);
        clock_rate_restore_and_reset();
        g_gpsdo_sync_generation.fetch_add(1, std::memory_order_acq_rel);
        g_gpsdo_sync_attempted = false;
        g_gpsdo_sync_ok = false;
        g_gpsdo_sync_error = 0;
#endif
        SetWindowTextW(g_start_stop, L"START");
        EnableWindow(g_server_edit, TRUE);
        EnableWindow(g_interval_edit, TRUE);
        EnableWindow(g_sync_check, TRUE);
#if NTP_LEO_ENABLED
        EnableWindow(g_gps_sync_check, g_gpsdo_connected);
#endif
        set_status(L"Disabled", kColorDisabled);
        set_detail(L"Stopped. Click START to query again.");
#if NTP_LEO_ENABLED
        update_gpsdo_text();
#endif
        SetEvent(g_wake_event);
    }
}

#if NTP_LEO_ENABLED
constexpr COLORREF kColorNtpTrace = RGB(72, 200, 255);
constexpr COLORREF kColorGpsdoTrace = RGB(255, 112, 220);
constexpr COLORREF kColorCompareTrace = RGB(255, 220, 40);
constexpr COLORREF kColorSatUsed = RGB(66, 220, 96);
constexpr COLORREF kColorSatTracked = RGB(76, 170, 230);

struct DetailPlot
{
    RECT outer{};
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;
};

void format_utc_full(int64_t unix_ns, wchar_t* buffer, size_t capacity)
{
    if (buffer == nullptr || capacity == 0)
        return;
    buffer[0] = L'\0';
    int64_t seconds = unix_ns / 1000000000LL;
    int64_t nanos = unix_ns % 1000000000LL;
    if (nanos < 0)
    {
        nanos += 1000000000LL;
        --seconds;
    }
    const int64_t ticks = (seconds + 11644473600LL) * 10000000LL + nanos / 100LL;
    if (ticks < 0)
    {
        std::wcscpy(buffer, L"unknown");
        return;
    }
    FILETIME file_time{};
    const uint64_t value = static_cast<uint64_t>(ticks);
    file_time.dwLowDateTime = static_cast<DWORD>(value & 0xffffffffULL);
    file_time.dwHighDateTime = static_cast<DWORD>(value >> 32);
    SYSTEMTIME utc{};
    if (!FileTimeToSystemTime(&file_time, &utc))
    {
        std::wcscpy(buffer, L"unknown");
        return;
    }
    std::swprintf(buffer, capacity, L"%04u-%02u-%02u %02u:%02u:%02u.%03u",
                  utc.wYear, utc.wMonth, utc.wDay, utc.wHour, utc.wMinute, utc.wSecond,
                  utc.wMilliseconds);
}

DetailPlot begin_detail_chart(HDC dc, RECT outer, const wchar_t* title, int axis_count)
{
    FillRect(dc, &outer, reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    FrameRect(dc, &outer, reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kColorChartText);
    SelectObject(dc, g_font_chart);
    RECT title_rect{outer.left + DP(8), outer.top + DP(4), outer.right - DP(8), outer.top + DP(23)};
    DrawTextW(dc, title, -1, &title_rect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    DetailPlot plot;
    plot.outer = outer;
    plot.left = outer.left + DP(axis_count >= 3 ? 108 : 58);
    plot.right = outer.right - DP(58);
    plot.top = outer.top + DP(25);
    plot.bottom = outer.bottom - DP(18);
    return plot;
}

void draw_detail_legend(HDC dc, RECT outer, const wchar_t* const* names,
                        const COLORREF* colors, int count, unsigned* hidden_mask,
                        int right_reserve = 0)
{
    int total = 0;
    for (int i = 0; i < count; ++i)
    {
        SIZE extent{};
        GetTextExtentPoint32W(dc, names[i], static_cast<int>(std::wcslen(names[i])), &extent);
        total += DP(51) + extent.cx;
    }
    int x = outer.right - DP(10) - right_reserve - total;
    const int y = outer.top + DP(5);
    for (int i = 0; i < count; ++i)
    {
        SIZE extent{};
        GetTextExtentPoint32W(dc, names[i], static_cast<int>(std::wcslen(names[i])), &extent);
        const bool visible = hidden_mask == nullptr ||
            chart_series_visible(*hidden_mask, i);
        const COLORREF swatch_color = visible ? colors[i] : kColorMuted;
        draw_legend_toggle(dc, x, y, visible, colors[i]);
        HPEN pen = CreatePen(PS_SOLID, std::max(1, DP(1)), swatch_color);
        const HGDIOBJ old_pen = SelectObject(dc, pen);
        MoveToEx(dc, x + DP(17), y + DP(7), nullptr);
        LineTo(dc, x + DP(34), y + DP(7));
        SelectObject(dc, old_pen);
        DeleteObject(pen);
        SetTextColor(dc, visible ? kColorChartText : kColorMuted);
        TextOutW(dc, x + DP(39), y, names[i], static_cast<int>(std::wcslen(names[i])));
        if (g_detail_legend_hit_count < kMaxDetailLegendHits && hidden_mask != nullptr)
        {
            g_detail_legend_hits[g_detail_legend_hit_count++] = LegendHitbox{
                RECT{x, y - DP(2), x + DP(51) + extent.cx - DP(2), y + DP(20)},
                hidden_mask, 1u << i};
        }
        x += DP(51) + extent.cx;
    }
}

// Small bordered "pin Y" toggle drawn at the right end of a chart's legend row.
// Returns its rectangle so the caller can register a click hitbox. Disabled
// (static limits active) draws muted; the caller then skips the hitbox.
RECT draw_detail_pin_button(HDC dc, RECT outer, const wchar_t* label,
                            bool active, bool enabled)
{
    const int y = outer.top + DP(5);
    SIZE extent{};
    GetTextExtentPoint32W(dc, label, static_cast<int>(std::wcslen(label)), &extent);
    const int width = extent.cx + DP(16);
    const RECT box{outer.right - DP(10) - width, y - DP(2),
                   outer.right - DP(7), y + DP(17)};
    const COLORREF edge = !enabled ? RGB(70, 74, 82)
        : (active ? kColorCompareTrace : RGB(120, 126, 136));
    HBRUSH brush = CreateSolidBrush(RGB(14, 15, 18));
    const HGDIOBJ old_brush = SelectObject(dc, brush);
    FillRect(dc, &box, brush);
    SelectObject(dc, old_brush);
    DeleteObject(brush);
    HPEN pen = CreatePen(PS_SOLID, 1, edge);
    const HGDIOBJ old_pen = SelectObject(dc, pen);
    Rectangle(dc, box.left, box.top, box.right, box.bottom);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
    SetTextColor(dc, !enabled ? kColorMuted
                              : (active ? kColorCompareTrace : kColorChartText));
    RECT text{box.left + DP(4), box.top, box.right - DP(4), box.bottom};
    DrawTextW(dc, label, -1, &text,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    return box;
}

void draw_detail_center_note(HDC dc, const DetailPlot& plot, const wchar_t* text)
{
    SetTextColor(dc, RGB(140, 148, 158));
    RECT rect{plot.left, plot.top, plot.right, plot.bottom};
    DrawTextW(dc, text, -1, &rect,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
}

int detail_axis_value_to_y(const DetailPlot& plot, const DetailAxisSpec& axis, double value)
{
    const double fraction = (value - axis.low) / (axis.high - axis.low);
    return plot.bottom - static_cast<int>(std::lround(fraction * (plot.bottom - plot.top)));
}

void draw_detail_axes(HDC dc, const DetailPlot& plot, const DetailAxisSpec* axes, int count)
{
    if (axes == nullptr || count <= 0)
        return;
    // Vertical grid: fixed four divisions on the time axis. Horizontal grid
    // follows the first visible Y axis so lines align with its labels.
    const DetailAxisSpec* grid_axis = nullptr;
    for (int i = 0; i < count; ++i)
    {
        if (axes[i].visible && axes[i].ticks > 1)
        {
            grid_axis = &axes[i];
            break;
        }
    }
    HPEN grid_pen = CreatePen(PS_SOLID, 1, kColorGrid);
    const HGDIOBJ old_pen = SelectObject(dc, grid_pen);
    for (int i = 0; i <= 4; ++i)
    {
        const int x = plot.left + static_cast<int>(std::lround(i / 4.0 * (plot.right - plot.left)));
        MoveToEx(dc, x, plot.top, nullptr);
        LineTo(dc, x, plot.bottom + 1);
    }
    if (grid_axis != nullptr)
    {
        for (int i = 0; i < grid_axis->ticks; ++i)
        {
            const int y = detail_axis_value_to_y(plot, *grid_axis, grid_axis->low + i * grid_axis->step);
            MoveToEx(dc, plot.left, y, nullptr);
            LineTo(dc, plot.right + 1, y);
        }
    }
    SelectObject(dc, old_pen);
    DeleteObject(grid_pen);

    for (int axis = 0; axis < count; ++axis)
    {
        if (!axes[axis].visible || axes[axis].ticks < 2)
            continue;
        // Skip every other label when ticks are tighter than the font so a
        // finer step never turns into overlapping digits.
        const int spacing = (plot.bottom - plot.top) / (axes[axis].ticks - 1);
        const int label_every = spacing < DP(12) ? 2 : 1;
        for (int i = 0; i < axes[axis].ticks; ++i)
        {
            double value = axes[axis].low + i * axes[axis].step;
            if (std::fabs(value) < 1e-12)
                value = 0.0;
            const int y = detail_axis_value_to_y(plot, axes[axis], value);
            wchar_t label[32] = {};
            std::swprintf(label, 32, L"%.4g", value);
            SetTextColor(dc, axes[axis].color);
            RECT label_rect{};
            UINT format = DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX;
            if (axis == 1)
            {
                label_rect = RECT{plot.right + DP(5), y - DP(8), plot.outer.right - DP(2), y + DP(8)};
                format |= DT_LEFT;
            }
            else if (axis == 2)
            {
                label_rect = RECT{plot.outer.left + DP(58), y - DP(8), plot.left - DP(5), y + DP(8)};
                format |= DT_RIGHT;
            }
            else
            {
                const int right_edge = count >= 3 ? plot.outer.left + DP(53) : plot.left - DP(5);
                label_rect = RECT{plot.outer.left + DP(2), y - DP(8), right_edge, y + DP(8)};
                format |= DT_RIGHT;
            }
            if (i % label_every == 0 || i == axes[axis].ticks - 1)
                DrawTextW(dc, label, -1, &label_rect, format);
        }
        // Grey dashed zero baseline for every scale whose range crosses zero.
        // It aligns with that axis's coloured 0 label, so the association stays
        // clear while the line itself reads as a reference, not as data.
        if (axes[axis].low < 0.0 && axes[axis].high > 0.0)
        {
            const int zero_y = detail_axis_value_to_y(plot, axes[axis], 0.0);
            HPEN zero_pen = CreatePen(PS_DASH, 1, kColorZeroBaseline);
            const HGDIOBJ zero_old = SelectObject(dc, zero_pen);
            MoveToEx(dc, plot.left, zero_y, nullptr);
            LineTo(dc, plot.right + 1, zero_y);
            SelectObject(dc, zero_old);
            DeleteObject(zero_pen);
        }
    }
    SetTextColor(dc, kColorChartText);
}

void draw_detail_series(HDC dc, const DetailPlot& plot, const std::vector<POINT>& points,
                        COLORREF color)
{
    if (points.empty())
        return;
    HPEN pen = CreatePen(PS_SOLID, std::max(1, DP(1)), color);
    const HGDIOBJ old_pen = SelectObject(dc, pen);
    const int old_clip = SaveDC(dc);
    IntersectClipRect(dc, plot.left, plot.top, plot.right + 1, plot.bottom + 1);
    if (points.size() == 1)
    {
        const HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, points[0].x - DP(2), points[0].y - DP(2),
                points[0].x + DP(2) + 1, points[0].y + DP(2) + 1);
        SelectObject(dc, old_brush);
    }
    else
    {
        Polyline(dc, points.data(), static_cast<int>(points.size()));
    }
    RestoreDC(dc, old_clip);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

// One plottable sample for the value cursor: screen position plus the raw
// value and sample time shown in the tooltip.
struct DetailCursorPoint
{
    int x = 0;
    int y = 0;
    double value = 0.0;
    uint64_t time = 0;
};

struct DetailCursorSeries
{
    std::vector<DetailCursorPoint> points;   // chronological; x maps to time
    const wchar_t* name = L"";
    COLORREF color = kColorChartText;
};

void draw_detail_cursor_dot(HDC dc, int x, int y, int radius, COLORREF color)
{
    const HBRUSH brush = CreateSolidBrush(color);
    const HGDIOBJ old_brush = SelectObject(dc, brush);
    Ellipse(dc, x - radius, y - radius, x + radius, y + radius);
    SelectObject(dc, old_brush);
    DeleteObject(brush);
}

// Per-chart value cursor. Without the pointer over the plot it marks the latest
// point of every visible series with its value, so a freshly opened window
// shows the current readings immediately. With the pointer inside the plot it
// draws a crosshair, a dot at each series' nearest point, and a tooltip with
// every value plus its sample time.
void draw_detail_cursor(HDC dc, const DetailPlot& plot, const DetailCursorSeries* series,
                        int count, uint64_t window_newest, const wchar_t* value_format)
{
    if (series == nullptr || count <= 0)
        return;
    const bool hovering = g_detail_mouse_over &&
        g_detail_mouse.x >= plot.left - 4 && g_detail_mouse.x <= plot.right + 4 &&
        g_detail_mouse.y >= plot.top && g_detail_mouse.y <= plot.bottom;

    if (!hovering)
    {
        struct Tag { int y = 0; wchar_t text[48] = {}; COLORREF color = kColorChartText; };
        Tag tags[8] = {};
        int tag_count = 0;
        for (int i = 0; i < count && tag_count < 8; ++i)
        {
            if (series[i].points.empty())
                continue;
            const DetailCursorPoint& latest = series[i].points.back();
            std::swprintf(tags[tag_count].text, 48, value_format, latest.value);
            tags[tag_count].y = latest.y;
            tags[tag_count].color = series[i].color;
            draw_detail_cursor_dot(dc, latest.x, latest.y, DP(2), series[i].color);
            ++tag_count;
        }
        if (tag_count == 0)
            return;
        for (int a = 1; a < tag_count; ++a)
        {
            const Tag value = tags[a];
            int b = a - 1;
            while (b >= 0 && tags[b].y > value.y)
            {
                tags[b + 1] = tags[b];
                --b;
            }
            tags[b + 1] = value;
        }
        int next_y = plot.top + DP(7);
        for (int i = 0; i < tag_count; ++i)
        {
            tags[i].y = std::max(tags[i].y, next_y);
            next_y = tags[i].y + DP(13);
        }
        const int overflow = next_y - DP(13) - (plot.bottom - DP(7));
        if (overflow > 0)
        {
            for (int i = 0; i < tag_count; ++i)
                tags[i].y -= overflow;
        }
        SetBkMode(dc, TRANSPARENT);
        for (int i = 0; i < tag_count; ++i)
        {
            SetTextColor(dc, tags[i].color);
            RECT rect{plot.left, tags[i].y - DP(7), plot.right - DP(4), tags[i].y + DP(7)};
            DrawTextW(dc, tags[i].text, -1, &rect,
                      DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        }
        return;
    }

    bool any_points = false;
    for (int i = 0; i < count; ++i)
    {
        if (!series[i].points.empty())
        {
            any_points = true;
            break;
        }
    }
    if (!any_points)
        return;

    HPEN cross_pen = CreatePen(PS_SOLID, 1, RGB(110, 116, 126));
    const HGDIOBJ cross_old = SelectObject(dc, cross_pen);
    MoveToEx(dc, g_detail_mouse.x, plot.top, nullptr);
    LineTo(dc, g_detail_mouse.x, plot.bottom);
    SelectObject(dc, cross_old);
    DeleteObject(cross_pen);

    struct Row { COLORREF color = kColorChartText; wchar_t text[112] = {}; };
    Row rows[8] = {};
    int row_count = 0;
    int box_width = 0;
    for (int i = 0; i < count && row_count < 8; ++i)
    {
        if (series[i].points.empty())
            continue;
        size_t best = 0;
        const int first_dx = g_detail_mouse.x > series[i].points[0].x
            ? g_detail_mouse.x - series[i].points[0].x
            : series[i].points[0].x - g_detail_mouse.x;
        int best_dx = first_dx;
        for (size_t p = 1; p < series[i].points.size(); ++p)
        {
            const int dx = g_detail_mouse.x > series[i].points[p].x
                ? g_detail_mouse.x - series[i].points[p].x
                : series[i].points[p].x - g_detail_mouse.x;
            if (dx < best_dx)
            {
                best_dx = dx;
                best = p;
            }
        }
        const DetailCursorPoint& point = series[i].points[best];
        draw_detail_cursor_dot(dc, point.x, point.y, DP(3), series[i].color);
        wchar_t value[32] = {};
        std::swprintf(value, 32, value_format, point.value);
        wchar_t when[24] = {};
        if (point.time >= window_newest)
            std::wcscpy(when, L"latest");
        else
            std::swprintf(when, 24, L"t -%.1fs",
                          static_cast<double>(window_newest - point.time) / 1.0e7);
        std::swprintf(rows[row_count].text, 112, L"%ls  %ls  (%ls)",
                      series[i].name, value, when);
        rows[row_count].color = series[i].color;
        SIZE extent{};
        GetTextExtentPoint32W(dc, rows[row_count].text,
                              static_cast<int>(std::wcslen(rows[row_count].text)), &extent);
        box_width = std::max(box_width, static_cast<int>(extent.cx));
        ++row_count;
    }
    if (row_count == 0)
        return;

    const int box_height = row_count * DP(15) + DP(8);
    int box_x = g_detail_mouse.x + DP(12);
    if (box_x + box_width + DP(10) > plot.right)
        box_x = g_detail_mouse.x - box_width - DP(22);
    if (box_x < plot.left)
        box_x = plot.left + DP(2);
    int box_y = g_detail_mouse.y - box_height / 2;
    box_y = std::clamp(box_y, plot.top + DP(2), plot.bottom - box_height - DP(2));

    const HBRUSH border_brush = CreateSolidBrush(RGB(120, 126, 136));
    const HBRUSH box_brush = CreateSolidBrush(RGB(18, 20, 24));
    const RECT box{box_x, box_y, box_x + box_width + DP(16), box_y + box_height};
    FillRect(dc, &box, border_brush);
    const RECT inner{box_x + DP(1), box_y + DP(1), box.right - DP(1), box.bottom - DP(1)};
    FillRect(dc, &inner, box_brush);
    DeleteObject(box_brush);
    DeleteObject(border_brush);
    SetBkMode(dc, TRANSPARENT);
    int text_y = box_y + DP(4);
    for (int i = 0; i < row_count; ++i)
    {
        SetTextColor(dc, rows[i].color);
        RECT rect{box_x + DP(8), text_y, box.right - DP(8), text_y + DP(15)};
        DrawTextW(dc, rows[i].text, -1, &rect,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
        text_y += DP(15);
    }
}

void draw_gps_stat_line(HDC dc, int x, int y, int width, const wchar_t* text,
                        HFONT font, COLORREF color)
{
    const int old_state = SaveDC(dc);
    SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    RECT rect{x, y, x + width, y + DP(19)};
    DrawTextW(dc, text, -1, &rect,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    RestoreDC(dc, old_state);
}

void draw_gps_stats_panel(HDC dc, RECT panel)
{
    draw_panel(dc, panel.left, panel.top, panel.right - panel.left, panel.bottom - panel.top);
    if (!g_gpsdo_connected)
    {
        draw_gps_stat_line(dc, panel.left + DP(14), panel.top + DP(14), panel.right - panel.left - DP(28),
                           L"GPSDO not connected - waiting for the Leo Bodnar Mini GPS Reference Clock.",
                           g_font_bold, kColorMuted);
        draw_gps_stat_line(dc, panel.left + DP(14), panel.top + DP(40), panel.right - panel.left - DP(28),
                           L"The statistics and charts below fill in automatically when the USB GPSDO is available.",
                           g_font_ui, kColorMuted);
        return;
    }

    const GpsDoState& state = g_gpsdo_state;
    const int x_left = panel.left + DP(12);
    const int col_gap = DP(18);
    const int col_width = (panel.right - panel.left - DP(24) - col_gap) / 2;
    const int x_right = x_left + col_width + col_gap;
    const int line_height = DP(20);
    const int y0 = panel.top + DP(9);

    wchar_t line[512] = {};
    wchar_t pulse_utc[64] = L"n/a";
    wchar_t pvt_utc[64] = L"unknown";
    wchar_t output[48] = {};
    if (state.pulse.valid && state.pulse.utc_valid && gpsdo_pulse_is_fresh(state))
        format_utc_full(state.pulse.utc_unix_ns, pulse_utc, 64);
    if (state.utc_valid)
        format_utc_full(state.utc_unix_ns, pvt_utc, 64);
    format_output_rate(state, output, 48);

    std::swprintf(line, 512, L"%ls [%ls]   fw %X.%02X",
                  state.product[0] != L'\0' ? state.product : L"Leo Bodnar Mini GPS",
                  state.serial, (state.firmware_raw >> 8) & 0xffU, state.firmware_raw & 0xffU);
    draw_gps_stat_line(dc, x_left, y0 + 0 * line_height, col_width, line, g_font_bold, kColorText);

    std::swprintf(line, 512, L"PLL %ls   GPS %ls   loss count %u   fix %ls   used %u sats",
                  state.pll_locked ? L"locked" : L"UNLOCKED",
                  state.gps_locked ? L"locked" : L"unlocked",
                  static_cast<unsigned>(state.signal_loss),
                  gpsdo_fix_text(state.fix_type), static_cast<unsigned>(state.satellites));
    draw_gps_stat_line(dc, x_left, y0 + 1 * line_height, col_width, line, g_font_ui, kColorText);

    std::swprintf(line, 512, L"tracked %u   in view %u   PDOP %.2f   RAIM %ls",
                  state.satellites_tracked, state.satellites_in_view, state.pdop,
                  state.pulse.valid ? (state.pulse.raim_active ? L"active" : L"not active") : L"n/a");
    draw_gps_stat_line(dc, x_left, y0 + 2 * line_height, col_width, line, g_font_ui, kColorText);

    const bool tacc_valid = state.utc_valid && state.time_acc_ns != 0xffffffffU;
    const bool facc_valid = state.has_clock && state.clock_freq_acc_psps != 0xffffffffU;
    std::swprintf(line, 512, L"time accuracy %ls%.0f ns   freq accuracy %ls%.2f ppb   qErr %ls%.1f ns",
                  tacc_valid ? L"+/- " : L"", tacc_valid ? static_cast<double>(state.time_acc_ns) : 0.0,
                  facc_valid ? L"+/- " : L"", facc_valid ? static_cast<double>(state.clock_freq_acc_psps) / 1000.0 : 0.0,
                  (state.pulse.valid && state.pulse.utc_valid && state.pulse.qerr_valid) ? L"" : L"n/a ",
                  (state.pulse.valid && state.pulse.utc_valid && state.pulse.qerr_valid)
                      ? static_cast<double>(state.pulse.qerr_ps) / 1000.0 : 0.0);
    draw_gps_stat_line(dc, x_left, y0 + 3 * line_height, col_width, line, g_font_ui, kColorText);

    if (g_gpsdo_pulse_offset_valid)
        std::swprintf(line, 512, L"Next pulse %ls UTC   GPSDO offset %+.3f ms", pulse_utc, g_gpsdo_pulse_offset_ms);
    else
        std::swprintf(line, 512, L"Next pulse %ls UTC   GPSDO offset n/a", pulse_utc);
    draw_gps_stat_line(dc, x_left, y0 + 4 * line_height, col_width, line, g_font_ui, kColorText);

    const bool clock_valid = state.has_clock && state.clock_time_acc_ns != 0xffffffffU;
    std::swprintf(line, 512, L"Clock bias %.2f us   drift %.2f ppb   clock tAcc %ls%.0f ns",
                  static_cast<double>(state.clock_bias_ns) / 1000.0,
                  static_cast<double>(state.clock_drift_nsps), clock_valid ? L"+/- " : L"",
                  clock_valid ? static_cast<double>(state.clock_time_acc_ns) : 0.0);
    draw_gps_stat_line(dc, x_left, y0 + 5 * line_height, col_width, line, g_font_ui, kColorText);

    std::swprintf(line, 512, L"NAV-PVT UTC %ls", pvt_utc);
    draw_gps_stat_line(dc, x_right, y0 + 0 * line_height, col_width, line, g_font_ui, kColorText);

    std::swprintf(line, 512, L"Lat %.6f deg   Lon %.6f deg   Alt %.1f m MSL",
                  state.latitude_deg, state.longitude_deg, state.altitude_m);
    draw_gps_stat_line(dc, x_right, y0 + 1 * line_height, col_width, line, g_font_ui, kColorText);

    std::swprintf(line, 512, L"hAcc %.1f m   vAcc %.1f m   sAcc %.2f m/s   speed %.2f m/s",
                  state.h_acc_m, state.v_acc_m, state.speed_acc_mps, state.speed_mps);
    draw_gps_stat_line(dc, x_right, y0 + 2 * line_height, col_width, line, g_font_ui, kColorText);

    std::swprintf(line, 512, L"Heading %.1f deg   PDOP %.2f   sat used %u   tracked %u   view %u",
                  state.heading_deg, state.pdop, static_cast<unsigned>(state.satellites),
                  state.satellites_tracked, state.satellites_in_view);
    draw_gps_stat_line(dc, x_right, y0 + 3 * line_height, col_width, line, g_font_ui, kColorText);

    wchar_t calibration_text[32] = L"n/a (needs NTP)";
    if (g_gpsdo_pulse_latency_valid.load())
        std::swprintf(calibration_text, 32, L"%.2f ms", g_gpsdo_pulse_latency_ms.load());
    std::swprintf(line, 512, L"Output %ls   drive %u mA   pulse cal %ls   fw %X.%02X",
                  output, static_cast<unsigned>(state.drive_ma), calibration_text,
                  (state.firmware_raw >> 8) & 0xffU, state.firmware_raw & 0xffU);
    draw_gps_stat_line(dc, x_right, y0 + 4 * line_height, col_width, line, g_font_ui, kColorText);

    if (g_clock_rate_active.load(std::memory_order_acquire))
        std::swprintf(line, 512, L"Rate steering %+.2f ppm   pulse latency %ls   UBX TIM-TP",
                      g_clock_rate_ppm.load(std::memory_order_acquire),
                      g_gpsdo_pulse_latency_valid.load() ? L"NTP-calibrated" : L"uncalibrated");
    else
        std::swprintf(line, 512, L"%ls", g_gpsdo_pulse_latency_valid.load()
                      ? L"UBX NAV-PVT / NAV-CLOCK / NAV-SAT / TIM-TP   pulse latency NTP-calibrated"
                      : L"UBX NAV-PVT / NAV-CLOCK / NAV-SAT / TIM-TP   pulse latency uncalibrated");
    draw_gps_stat_line(dc, x_right, y0 + 5 * line_height, col_width, line, g_font_ui, kColorMuted);
}

chart_window::Span visible_chart_window()
{
    uint64_t newest = 0;
    uint64_t earliest = UINT64_MAX;
    for (const ChartPoint& point : g_compare_history)
    {
        if (!point.usable)
            continue;
        newest = std::max(newest, point.utc_filetime);
        earliest = std::min(earliest, point.utc_filetime);
    }
    for (const GpsChartPoint& point : g_gps_history)
    {
        newest = std::max(newest, point.utc_filetime);
        earliest = std::min(earliest, point.utc_filetime);
    }
    return chart_window::compute(earliest, newest, g_chart_window_seconds.load());
}

void draw_comparison_chart(HDC dc, RECT outer)
{
    const int old_state = SaveDC(dc);
    DetailPlot plot = begin_detail_chart(dc, outer, L"NTP vs GPSDO clock offset [ms]", 2);
    static const wchar_t* names[3] = {L"NTP offset", L"GPSDO offset", L"NTP - GPSDO"};
    static const COLORREF colors[3] = {kColorNtpTrace, kColorGpsdoTrace, kColorCompareTrace};
    const bool static_limits = g_comparison_static_set;
    const wchar_t* pin_label = static_limits
        ? L"Y fixed" : (g_comparison_pin.active ? L"pinned" : L"pin Y");
    SIZE pin_extent{};
    GetTextExtentPoint32W(dc, pin_label, static_cast<int>(std::wcslen(pin_label)),
                          &pin_extent);
    draw_detail_legend(dc, outer, names, colors, 3, &g_chart_hidden.comparison,
                       pin_extent.cx + DP(16) + DP(10));
    const RECT pin_rect = draw_detail_pin_button(dc, outer, pin_label,
                                                 g_comparison_pin.active, !static_limits);
    if (!static_limits && g_detail_legend_hit_count < kMaxDetailLegendHits)
    {
        g_detail_legend_hits[g_detail_legend_hit_count++] = LegendHitbox{
            pin_rect, nullptr, 0, 1, &g_comparison_pin,
            &g_comparison_axis_now, 1};
    }

    const chart_window::Span window = visible_chart_window();
    if (!window.has_data)
    {
        draw_detail_center_note(dc, plot,
            L"No samples yet - START with NTP and/or the GPSDO connected");
        RestoreDC(dc, old_state);
        return;
    }
    const double span_seconds = window.seconds;
    const uint64_t oldest = window.oldest;
    const uint64_t actual_window = window.newest > oldest ? window.newest - oldest : 1;
    const double denominator = static_cast<double>(actual_window);

    std::vector<POINT> ntp_points;
    std::vector<POINT> gps_points;
    std::vector<POINT> diff_points;
    std::vector<double> ntp_values;
    std::vector<double> gps_values;
    std::vector<double> diff_values;
    std::vector<uint64_t> ntp_times;
    std::vector<uint64_t> gps_times;
    std::vector<uint64_t> diff_times;
    auto map_x = [&](uint64_t when) -> int
    {
        const double fraction = static_cast<double>(when - oldest) / denominator;
        return plot.left + static_cast<int>(std::lround(fraction * (plot.right - plot.left)));
    };

    for (const ChartPoint& point : g_compare_history)
    {
        if (!point.usable || !chart_window::contains(window, point.utc_filetime))
            continue;
        ntp_values.push_back(point.offset_ms);
        ntp_times.push_back(point.utc_filetime);
        ntp_points.push_back(POINT{map_x(point.utc_filetime), 0});
    }
    for (const GpsChartPoint& point : g_gps_history)
    {
        if (!chart_window::contains(window, point.utc_filetime))
            continue;
        gps_values.push_back(point.pulse_offset_ms);
        gps_times.push_back(point.utc_filetime);
        gps_points.push_back(POINT{map_x(point.utc_filetime), 0});
    }
    for (const ChartPoint& ntp : g_compare_history)
    {
        if (!ntp.usable || !chart_window::contains(window, ntp.utc_filetime))
            continue;
        const auto it = std::lower_bound(g_gps_history.begin(), g_gps_history.end(),
            ntp.utc_filetime, [](const GpsChartPoint& gps, uint64_t when)
            { return gps.utc_filetime < when; });
        const GpsChartPoint* nearest = nullptr;
        uint64_t best_delta = UINT64_MAX;
        if (it != g_gps_history.end())
        {
            const uint64_t delta = it->utc_filetime - ntp.utc_filetime;
            best_delta = delta;
            nearest = &*it;
        }
        if (it != g_gps_history.begin())
        {
            const auto previous = it - 1;
            const uint64_t delta = ntp.utc_filetime - previous->utc_filetime;
            if (delta < best_delta)
            {
                best_delta = delta;
                nearest = &*previous;
            }
        }
        if (nearest != nullptr && best_delta < 20000000ULL)
        {
            diff_values.push_back(ntp.offset_ms - nearest->pulse_offset_ms);
            diff_times.push_back(ntp.utc_filetime);
            diff_points.push_back(POINT{map_x(ntp.utc_filetime), 0});
        }
    }
    if (ntp_values.empty() && gps_values.empty())
    {
        draw_detail_center_note(dc, plot, L"No samples in the visible time window");
        RestoreDC(dc, old_state);
        return;
    }

    // One shared scale and one zero baseline for the whole comparison chart:
    // the range pools the min/max of every visible series, so showing a single
    // series gives it the full resolution of the axis (ideal for inspecting
    // NTP wiggles), while two or three visible series are compared on the
    // same yardstick. Hiding a series through the legend re-pools the scale.
    const bool series_visible[3] = {
        chart_series_visible(g_chart_hidden.comparison, 0),
        chart_series_visible(g_chart_hidden.comparison, 1),
        chart_series_visible(g_chart_hidden.comparison, 2)
    };
    double pool_min = 0.0;
    double pool_max = 0.0;
    bool pooled = false;
    auto pool_series = [&](const std::vector<double>& values, bool visible)
    {
        if (!visible || values.empty())
            return;
        const double series_min = *std::min_element(values.begin(), values.end());
        const double series_max = *std::max_element(values.begin(), values.end());
        if (!pooled)
        {
            pool_min = series_min;
            pool_max = series_max;
            pooled = true;
        }
        else
        {
            pool_min = std::min(pool_min, series_min);
            pool_max = std::max(pool_max, series_max);
        }
    };
    pool_series(ntp_values, series_visible[0]);
    pool_series(gps_values, series_visible[1]);
    pool_series(diff_values, series_visible[2]);

    // Axis priority: fixed limits from the settings dialog, then a pinned
    // scale, then the automatic pooled range of the visible series.
    DetailAxisSpec shared_axis;
    shared_axis.color = kColorChartText;   // shared scale: neutral label colour
    shared_axis.visible = true;
    if (static_limits)
    {
        shared_axis.ticks = chart_window::nice_axis_range(
            g_comparison_static_low, g_comparison_static_high, 8,
            shared_axis.low, shared_axis.high, shared_axis.step);
    }
    else if (g_comparison_pin.active && g_comparison_pin.axis_count >= 1 &&
             g_comparison_pin.axes[0].ticks >= 2)
    {
        shared_axis = g_comparison_pin.axes[0];
        shared_axis.color = kColorChartText;
        shared_axis.visible = true;
    }
    else if (pooled)
    {
        shared_axis.ticks = chart_window::nice_axis_range(pool_min, pool_max, 8,
                                                          shared_axis.low, shared_axis.high,
                                                          shared_axis.step);
    }
    g_comparison_axis_now = shared_axis;   // frozen into the pin on the next click
    draw_detail_axes(dc, plot, &shared_axis, 1);

    auto set_y = [&](std::vector<POINT>& points, const std::vector<double>& series_values,
                     const DetailAxisSpec& axis)
    {
        for (size_t i = 0; i < points.size() && i < series_values.size(); ++i)
        {
            const double fraction = (series_values[i] - axis.low) / (axis.high - axis.low);
            points[i].y = plot.bottom - static_cast<int>(std::lround(
                fraction * (plot.bottom - plot.top)));
        }
    };
    set_y(ntp_points, ntp_values, shared_axis);
    set_y(gps_points, gps_values, shared_axis);
    set_y(diff_points, diff_values, shared_axis);
    if (series_visible[0])
        draw_detail_series(dc, plot, ntp_points, kColorNtpTrace);
    if (series_visible[1])
        draw_detail_series(dc, plot, gps_points, kColorGpsdoTrace);
    if (series_visible[2])
        draw_detail_series(dc, plot, diff_points, kColorCompareTrace);

    std::vector<DetailCursorSeries> cursor;
    cursor.reserve(3);
    auto add_cursor_series = [&](const std::vector<POINT>& points,
                                 const std::vector<double>& values,
                                 const std::vector<uint64_t>& times,
                                 const wchar_t* name, COLORREF color, bool visible)
    {
        if (!visible)
            return;
        DetailCursorSeries series;
        series.name = name;
        series.color = color;
        series.points.reserve(points.size());
        for (size_t i = 0; i < points.size() && i < values.size() && i < times.size(); ++i)
            series.points.push_back(
                DetailCursorPoint{points[i].x, points[i].y, values[i], times[i]});
        cursor.push_back(series);
    };
    add_cursor_series(ntp_points, ntp_values, ntp_times, names[0],
                      kColorNtpTrace, series_visible[0]);
    add_cursor_series(gps_points, gps_values, gps_times, names[1],
                      kColorGpsdoTrace, series_visible[1]);
    add_cursor_series(diff_points, diff_values, diff_times, names[2],
                      kColorCompareTrace, series_visible[2]);
    draw_detail_cursor(dc, plot, cursor.data(), static_cast<int>(cursor.size()),
                       window.newest, L"%+.3f ms");

    wchar_t time_labels[5][16] = {};
    for (int i = 0; i < 5; ++i)
    {
        if (i == 4)
            std::wcscpy(time_labels[i], L"now");
        else
            std::swprintf(time_labels[i], 16, L"%ds",
                          -static_cast<int>(std::lround(span_seconds * (4 - i) / 4.0)));
        const int x = plot.left + (plot.right - plot.left) * i / 4;
        RECT label_rect{x - DP(28), plot.bottom + DP(3), x + DP(28), plot.bottom + DP(18)};
        if (i == 4)
            label_rect = RECT{plot.right - DP(56), plot.bottom + DP(3), plot.right, plot.bottom + DP(18)};
        if (i == 0)
            label_rect = RECT{plot.left, plot.bottom + DP(3), plot.left + DP(56), plot.bottom + DP(18)};
        DrawTextW(dc, time_labels[i], -1, &label_rect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    const bool any_visible = series_visible[0] || series_visible[1] || series_visible[2];
    if (!any_visible)
    {
        draw_detail_center_note(dc, plot,
            L"All series hidden - click a legend entry to show one");
    }
    else if (ntp_values.empty())
    {
        SetTextColor(dc, kColorMuted);
        RECT note{plot.left + DP(4), plot.top + DP(2), plot.right - DP(4), plot.top + DP(18)};
        DrawTextW(dc, g_ntp_enabled_for_run
            ? L"No usable NTP samples in this window - widen it or check the NTP reply status"
            : L"NTP queries are off for this run - fill NTP Server to add the NTP comparison lines",
                  -1, &note, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    RestoreDC(dc, old_state);
}

void draw_gps_history_chart(HDC dc, RECT outer, const wchar_t* title,
                            const wchar_t* series0_name, const wchar_t* series1_name,
                            int series0, int series1, COLORREF color0, COLORREF color1,
                            unsigned* hidden_mask, const wchar_t* value_format,
                            DetailAxisPin* pin, DetailAxisSpec* axes_now)
{
    const int old_state = SaveDC(dc);
    DetailPlot plot = begin_detail_chart(dc, outer, title, 2);
    const wchar_t* names[2] = {series0_name, series1_name};
    const COLORREF colors[2] = {color0, color1};
    const wchar_t* pin_label = (pin != nullptr && pin->active) ? L"pinned" : L"pin Y";
    SIZE pin_extent{};
    GetTextExtentPoint32W(dc, pin_label, static_cast<int>(std::wcslen(pin_label)),
                          &pin_extent);
    draw_detail_legend(dc, outer, names, colors, 2, hidden_mask,
                       pin_extent.cx + DP(16) + DP(10));
    const RECT pin_rect = draw_detail_pin_button(dc, outer, pin_label,
                                                 pin != nullptr && pin->active, true);
    if (pin != nullptr && axes_now != nullptr &&
        g_detail_legend_hit_count < kMaxDetailLegendHits)
    {
        g_detail_legend_hits[g_detail_legend_hit_count++] = LegendHitbox{
            pin_rect, nullptr, 0, 1, pin, axes_now, 2};
    }
    if (g_gps_history.empty())
    {
        draw_detail_center_note(dc, plot, L"Waiting for GPSDO time samples...");
        RestoreDC(dc, old_state);
        return;
    }
    const chart_window::Span window = visible_chart_window();
    auto value_of = [](const GpsChartPoint& point, int series) -> double
    {
        switch (series)
        {
        case 0: return point.t_acc_ns;
        case 1: return point.pulse_qerr_ns;
        case 2: return point.freq_acc_ppb;
        case 3: return point.clock_drift_ppb;
        default: return 0.0;
        }
    };
    std::vector<uint64_t> times;
    std::vector<double> values0;
    std::vector<double> values1;
    times.reserve(g_gps_history.size());
    values0.reserve(g_gps_history.size());
    values1.reserve(g_gps_history.size());
    for (const GpsChartPoint& point : g_gps_history)
    {
        if (!chart_window::contains(window, point.utc_filetime))
            continue;
        times.push_back(point.utc_filetime);
        values0.push_back(value_of(point, series0));
        values1.push_back(value_of(point, series1));
    }
    if (values0.empty())
    {
        draw_detail_center_note(dc, plot, L"No GPSDO samples in the visible window");
        RestoreDC(dc, old_state);
        return;
    }
    DetailAxisSpec axes[2];
    axes[0].color = color0;
    axes[0].visible = chart_series_visible(*hidden_mask, 0);
    axes[0].ticks = chart_window::nice_axis_range(
        *std::min_element(values0.begin(), values0.end()),
        *std::max_element(values0.begin(), values0.end()),
        8, axes[0].low, axes[0].high, axes[0].step);
    axes[1].color = color1;
    axes[1].visible = chart_series_visible(*hidden_mask, 1);
    axes[1].ticks = chart_window::nice_axis_range(
        *std::min_element(values1.begin(), values1.end()),
        *std::max_element(values1.begin(), values1.end()),
        8, axes[1].low, axes[1].high, axes[1].step);
    if (pin != nullptr && pin->active && pin->axis_count >= 2 &&
        pin->axes[0].ticks >= 2 && pin->axes[1].ticks >= 2)
    {
        axes[0] = pin->axes[0];
        axes[1] = pin->axes[1];
    }
    if (axes_now != nullptr)
    {
        axes_now[0] = axes[0];
        axes_now[1] = axes[1];
    }
    draw_detail_axes(dc, plot, axes, 2);

    const double denominator = static_cast<double>(
        window.newest > window.oldest ? window.newest - window.oldest : 1);
    auto build_points = [&](const std::vector<double>& values,
                            const DetailAxisSpec& axis) -> std::vector<POINT>
    {
        std::vector<POINT> points;
        points.reserve(values.size());
        for (size_t i = 0; i < values.size(); ++i)
        {
            const double x_fraction = static_cast<double>(times[i] - window.oldest) / denominator;
            const int x = plot.left + static_cast<int>(std::lround(
                x_fraction * (plot.right - plot.left)));
            const double fraction = (values[i] - axis.low) / (axis.high - axis.low);
            const int y = plot.bottom - static_cast<int>(std::lround(
                fraction * (plot.bottom - plot.top)));
            points.push_back(POINT{x, y});
        }
        return points;
    };
    if (axes[0].visible)
        draw_detail_series(dc, plot, build_points(values0, axes[0]), color0);
    if (axes[1].visible)
        draw_detail_series(dc, plot, build_points(values1, axes[1]), color1);

    std::vector<DetailCursorSeries> cursor;
    cursor.reserve(2);
    auto add_cursor_series = [&](const std::vector<double>& values,
                                 const DetailAxisSpec& axis, const wchar_t* name,
                                 COLORREF color, bool visible)
    {
        if (!visible)
            return;
        DetailCursorSeries series;
        series.name = name;
        series.color = color;
        series.points.reserve(values.size());
        for (size_t i = 0; i < values.size(); ++i)
        {
            const int x = plot.left + static_cast<int>(std::lround(
                static_cast<double>(times[i] - window.oldest) / denominator *
                (plot.right - plot.left)));
            const double fraction = (values[i] - axis.low) / (axis.high - axis.low);
            const int y = plot.bottom - static_cast<int>(std::lround(
                fraction * (plot.bottom - plot.top)));
            series.points.push_back(DetailCursorPoint{x, y, values[i], times[i]});
        }
        cursor.push_back(series);
    };
    add_cursor_series(values0, axes[0], names[0], color0, axes[0].visible);
    add_cursor_series(values1, axes[1], names[1], color1, axes[1].visible);
    draw_detail_cursor(dc, plot, cursor.data(), static_cast<int>(cursor.size()),
                       window.newest, value_format);

    if (!axes[0].visible && !axes[1].visible)
        draw_detail_center_note(dc, plot, L"All series hidden - click a legend entry to show one");

    RECT left_label{plot.left, plot.bottom + DP(3), plot.left + DP(70), plot.bottom + DP(18)};
    RECT right_label{plot.right - DP(70), plot.bottom + DP(3), plot.right, plot.bottom + DP(18)};
    DrawTextW(dc, L"older", -1, &left_label, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    DrawTextW(dc, L"now", -1, &right_label, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RestoreDC(dc, old_state);
}

void draw_satellite_chart(HDC dc, RECT outer)
{
    wchar_t title[300] = {};
    std::swprintf(title, 300,
                  L"Satellites - C/N0 [dB-Hz]   used %u   tracked %u   in view %u",
                  static_cast<unsigned>(g_gpsdo_state.satellites),
                  g_gpsdo_state.satellites_tracked, g_gpsdo_state.satellites_in_view);
    const int old_state = SaveDC(dc);
    DetailPlot plot = begin_detail_chart(dc, outer, title, 1);
    static const wchar_t* names[2] = {L"used", L"tracked"};
    static const COLORREF colors[2] = {kColorSatUsed, kColorSatTracked};
    draw_detail_legend(dc, outer, names, colors, 2, &g_chart_hidden.satellite);
    plot.left = outer.left + DP(34);
    plot.right = outer.right - DP(8);
    plot.bottom = outer.bottom - DP(20);

    GpsDoSatellite active[GPSDO_MAX_SATELLITES];
    unsigned active_count = 0;
    if (g_gpsdo_connected)
    {
        for (unsigned i = 0; i < g_gpsdo_state.satellite_count && i < GPSDO_MAX_SATELLITES; ++i)
        {
            if (g_gpsdo_state.satellite_list[i].cno > 0)
                active[active_count++] = g_gpsdo_state.satellite_list[i];
        }
    }
    if (active_count == 0)
    {
        draw_detail_center_note(dc, plot,
            g_gpsdo_connected ? L"Waiting for UBX NAV-SAT satellite data..." : L"Waiting for the GPSDO...");
        RestoreDC(dc, old_state);
        return;
    }

    HPEN grid_pen = CreatePen(PS_SOLID, 1, kColorGrid);
    const HGDIOBJ old_pen = SelectObject(dc, grid_pen);
    SetTextColor(dc, kColorChartText);
    for (int i = 0; i <= 3; ++i)
    {
        const double fraction = static_cast<double>(i) / 3.0;
        const int y = plot.bottom - static_cast<int>(std::lround(fraction * (plot.bottom - plot.top)));
        MoveToEx(dc, plot.left, y, nullptr);
        LineTo(dc, plot.right + 1, y);
        wchar_t label[16] = {};
        std::swprintf(label, 16, L"%.0f", 60.0 * fraction);
        RECT label_rect{outer.left + DP(3), y - DP(8), plot.left - DP(4), y + DP(8)};
        DrawTextW(dc, label, -1, &label_rect, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    SelectObject(dc, old_pen);
    DeleteObject(grid_pen);

    const double slot_width = static_cast<double>(plot.right - plot.left) / static_cast<double>(active_count);
    const int bar_width = std::max(1, static_cast<int>(std::floor(slot_width)) - 1);
    const bool show_labels = slot_width >= DP(11);
    for (unsigned i = 0; i < active_count; ++i)
    {
        const GpsDoSatellite& sat = active[i];
        const double fraction = std::min(60.0, static_cast<double>(sat.cno)) / 60.0;
        const int bar_height = static_cast<int>(std::lround(fraction * (plot.bottom - plot.top)));
        const int x = plot.left + static_cast<int>(std::lround(i * slot_width)) + 1;
        const bool visible = chart_series_visible(g_chart_hidden.satellite, sat.used ? 0 : 1);
        if (visible)
        {
            RECT bar{x, plot.bottom - bar_height, x + bar_width, plot.bottom};
            const HBRUSH brush = CreateSolidBrush(sat.used ? kColorSatUsed : kColorSatTracked);
            FillRect(dc, &bar, brush);
            DeleteObject(brush);
        }
        if (show_labels)
        {
            wchar_t id[16] = {};
            std::swprintf(id, 16, L"%u", static_cast<unsigned>(sat.sv_id));
            RECT id_rect{x - 2, plot.bottom + DP(2), x + bar_width + 2, plot.bottom + DP(18)};
            DrawTextW(dc, id, -1, &id_rect,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        }
    }
    RestoreDC(dc, old_state);
}

void draw_gps_details_page(HDC dc, int width, int height)
{
    g_detail_legend_hit_count = 0;
    RECT client{0, 0, width, height};
    FillRect(dc, &client, g_bg_brush);
    const int margin = DP(14);
    const int gap = DP(8);
    const int top = DP(12);
    RECT stats{margin, top, width - margin, top + DP(144)};
    draw_gps_stats_panel(dc, stats);
    int y = stats.bottom + gap;
    RECT comparison{margin, y, width - margin, y + DP(146)};
    draw_comparison_chart(dc, comparison);
    y = comparison.bottom + gap;
    const int half = (width - 2 * margin - gap) / 2;
    RECT accuracy{margin, y, margin + half, y + DP(146)};
    RECT frequency{margin + half + gap, y, width - margin, y + DP(146)};
    draw_gps_history_chart(dc, accuracy, L"GPS time accuracy [ns]",
                           L"tAcc [ns]", L"qErr [ns]", 0, 1,
                           kColorNtpTrace, kColorGpsdoTrace, &g_chart_hidden.accuracy,
                           L"%+.1f ns", &g_accuracy_pin, g_accuracy_axes_now);
    draw_gps_history_chart(dc, frequency, L"Receiver frequency [ppb]",
                           L"freq acc [ppb]", L"clock drift [ppb]", 2, 3,
                           kColorNtpTrace, kColorCompareTrace, &g_chart_hidden.frequency,
                           L"%+.2f ppb", &g_frequency_pin, g_frequency_axes_now);
    y = accuracy.bottom + gap;
    RECT satellites{margin, y, width - margin, height - margin - DP(26)};
    draw_satellite_chart(dc, satellites);

    const int hint_state = SaveDC(dc);
    SelectObject(dc, g_font_chart);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kColorMuted);
    RECT hint{margin, height - margin - DP(21), width - margin - DP(132), height - margin};
    DrawTextW(dc, L"Click a chart legend entry to hide/show that series  |  "
                  L"Hover a chart for point values; the latest reading shows when idle",
              -1, &hint,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    RestoreDC(dc, hint_state);
}

void paint_gps_details(HWND hwnd)
{
    PAINTSTRUCT ps{};
    HDC dc = BeginPaint(hwnd, &ps);
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = std::max(1, static_cast<int>(client.right - client.left));
    const int height = std::max(1, static_cast<int>(client.bottom - client.top));
    HDC memory_dc = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    const HGDIOBJ old_bitmap = SelectObject(memory_dc, bitmap);
    draw_gps_details_page(memory_dc, width, height);
    BitBlt(dc, 0, 0, width, height, memory_dc, 0, 0, SRCCOPY);
    SelectObject(memory_dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory_dc);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK gps_details_window_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        SetTimer(hwnd, 1, 250, nullptr);
        g_detail_sync_button = CreateWindowExW(0, L"BUTTON", L"Sync settings...",
                                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                             0, 0, 10, 10, hwnd,
                                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SYNC_SETTINGS_BUTTON)),
                                             GetModuleHandleW(nullptr), nullptr);
        SendMessageW(g_detail_sync_button, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
        return 0;
    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED && g_detail_sync_button != nullptr)
        {
            RECT client{};
            GetClientRect(hwnd, &client);
            SetWindowPos(g_detail_sync_button, nullptr, client.right - DP(14) - DP(120),
                         client.bottom - DP(14) - DP(24), DP(120), DP(24), SWP_NOZORDER);
        }
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_SYNC_SETTINGS_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            show_sync_settings_dialog(hwnd);
            return 0;
        }
        return 0;
    case WM_TIMER:
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_gps_details(hwnd);
        return 0;
    case WM_LBUTTONDOWN:
    {
        const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        if (toggle_legend_at(g_detail_legend_hits, g_detail_legend_hit_count, point))
            InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE:
    {
        g_detail_mouse = POINT{static_cast<short>(LOWORD(lParam)),
                               static_cast<short>(HIWORD(lParam))};
        g_detail_mouse_over = true;
        TRACKMOUSEEVENT tme{sizeof(TRACKMOUSEEVENT), TME_LEAVE | TME_NONCLIENT, hwnd, 0};
        TrackMouseEvent(&tme);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSELEAVE:
    case WM_NCMOUSELEAVE:
        g_detail_mouse_over = false;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(hwnd, &point);
            if (legend_contains(g_detail_legend_hits, g_detail_legend_hit_count, point))
            {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        if (g_gps_details_hwnd == hwnd)
            g_gps_details_hwnd = nullptr;
        g_detail_sync_button = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

void show_gps_details_window(HWND owner)
{
    if (g_gps_details_hwnd != nullptr && IsWindow(g_gps_details_hwnd))
    {
        ShowWindow(g_gps_details_hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_gps_details_hwnd);
        // Redraw immediately so a re-shown window never lags one timer tick
        // behind the newest samples.
        InvalidateRect(g_gps_details_hwnd, nullptr, FALSE);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = gps_details_window_proc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (window_class.hIcon == nullptr)
        window_class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    window_class.hIconSm = window_class.hIcon;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = L"NtpClientGpsDetails";
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect{0, 0, DP(920), DP(640)};
    AdjustWindowRectEx(&rect, style, FALSE, 0);
    const int window_width = rect.right - rect.left;
    const int window_height = rect.bottom - rect.top;
    RECT owner_rect{};
    GetWindowRect(owner, &owner_rect);
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - window_width) / 2;
    int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - window_height) / 2;
    if (x < work_area.left) x = work_area.left;
    if (y < work_area.top) y = work_area.top;
    if (x + window_width > work_area.right) x = work_area.right - window_width;
    if (y + window_height > work_area.bottom) y = work_area.bottom - window_height;

    g_gps_details_hwnd = CreateWindowExW(0, L"NtpClientGpsDetails", L"GPSDO Stats & Charts",
                                         style, x, y, window_width, window_height,
                                         owner, nullptr, instance, nullptr);
    if (g_gps_details_hwnd != nullptr)
    {
        ShowWindow(g_gps_details_hwnd, SW_SHOWNORMAL);
        UpdateWindow(g_gps_details_hwnd);
    }
}

// ---------------------------------------------------------------------------
// NMEA 0183 monitor window: manual COM port selection, Connect/Disconnect
// controls, and native diagnostic charts fed by the sealed-epoch telemetry
// history. This path stays strictly monitor-only: nothing here touches the
// UBX HID reader, the TIM-TP pulse discipline or the NTP logic.
// ---------------------------------------------------------------------------

enum : int
{
    IDC_NMEA_PORT_LABEL = 4201,
    IDC_NMEA_PORT_COMBO,
    IDC_NMEA_REFRESH_BUTTON,
    IDC_NMEA_CONNECT_BUTTON,
    IDC_NMEA_STATUS_LABEL,
    IDC_NMEA_CLEAR_BUTTON,
    IDC_NMEA_TAB_CONTROL,
};

enum : int
{
    NMEA_TAB_STATS = 0,
    NMEA_TAB_SKYPLOT,
    NMEA_TAB_CN0,
    NMEA_TAB_DOP,
    NMEA_TAB_POSITION,
    NMEA_TAB_LATENCY,
    NMEA_TAB_COUNT
};

void nmea_monitor_callback(void* context, const NmeaState& state, unsigned events);

// Constellation colors shared by every NMEA chart.
constexpr COLORREF kNmeaColorGp = RGB(79, 195, 247);
constexpr COLORREF kNmeaColorGl = RGB(255, 138, 101);
constexpr COLORREF kNmeaColorGa = RGB(255, 213, 79);
constexpr COLORREF kNmeaColorGb = RGB(240, 98, 146);
constexpr COLORREF kNmeaColorGi = RGB(174, 213, 129);
constexpr COLORREF kNmeaColorGq = RGB(126, 87, 194);
constexpr COLORREF kNmeaColorGn = RGB(207, 216, 220);
constexpr COLORREF kNmeaColorOther = RGB(158, 158, 158);
constexpr double kNmeaPi = 3.14159265358979323846;

COLORREF nmea_talker_color(const char* talker)
{
    if (talker == nullptr || talker[0] != 'G')
        return kNmeaColorOther;
    switch (talker[1])
    {
    case 'P':
        return kNmeaColorGp;
    case 'L':
        return kNmeaColorGl;
    case 'A':
        return kNmeaColorGa;
    case 'B':
        return kNmeaColorGb;
    case 'I':
        return kNmeaColorGi;
    case 'Q':
        return kNmeaColorGq;
    case 'N':
        return kNmeaColorGn;
    default:
        return kNmeaColorOther;
    }
}

// Maps a two-letter talker to a legend slot index (0 = GP ... 6 = GN), or -1.
int nmea_talker_legend_slot(const char* talker)
{
    if (talker == nullptr || talker[0] != 'G')
        return -1;
    switch (talker[1])
    {
    case 'P':
        return 0;
    case 'L':
        return 1;
    case 'A':
        return 2;
    case 'B':
        return 3;
    case 'I':
        return 4;
    case 'Q':
        return 5;
    case 'N':
        return 6;
    default:
        return -1;
    }
}

// Copies the retained epochs (oldest first) into the UI scratch vector. Paint
// path only; the vector keeps its storage between refreshes so a full hour of
// epochs is not re-allocated on every 250 ms repaint.
void nmea_refresh_epoch_snapshot()
{
    const int capacity = g_nmea_history.size();
    if (capacity <= 0)
    {
        g_nmea_epoch_scratch.clear();
        return;
    }
    if (static_cast<size_t>(capacity) > g_nmea_epoch_scratch.size())
        g_nmea_epoch_scratch.resize(static_cast<size_t>(capacity));
    g_nmea_history.copy_oldest(g_nmea_epoch_scratch.data(), capacity);
}

const wchar_t* nmea_selected_port_name()
{
    if (g_nmea_port_combo == nullptr)
        return nullptr;
    const int index = ComboBox_GetCurSel(g_nmea_port_combo);
    if (index < 0 || static_cast<size_t>(index) >= g_nmea_com_ports.size())
        return nullptr;
    return g_nmea_com_ports[static_cast<size_t>(index)].name;
}

void save_nmea_settings(const wchar_t* port)
{
    wchar_t path[400] = {};
    if (!settings_ini_path(path, 400) || port == nullptr || port[0] == L'\0')
        return;
    WritePrivateProfileStringW(L"NmeaSettings", L"PortName", port, path);
}

// Rebuilds the port dropdown. "preferred" (a COM name such as "COM4") wins;
// otherwise the Leo Bodnar Mini is pre-selected, then the first port.
void nmea_populate_port_combo(const wchar_t* preferred)
{
    if (g_nmea_port_combo == nullptr)
        return;
    NmeaComPortInfo ports[64];
    const int count = nmea_enumerate_com_ports(ports, 64);
    g_nmea_com_ports.assign(ports, ports + count);
    ComboBox_ResetContent(g_nmea_port_combo);
    int selected = -1;
    int leo_selected = -1;
    for (int i = 0; i < count; ++i)
    {
        wchar_t label[256] = {};
        if (ports[i].label[0] != L'\0')
        {
            if (ports[i].leo_bodnar)
                std::swprintf(label, 256, L"%ls  -  %ls  [Leo Bodnar Mini]",
                              ports[i].name, ports[i].label);
            else
                std::swprintf(label, 256, L"%ls  -  %ls", ports[i].name, ports[i].label);
        }
        else
        {
            std::swprintf(label, 256, ports[i].leo_bodnar
                ? L"%ls  [Leo Bodnar Mini]" : L"%ls", ports[i].name);
        }
        const int index = ComboBox_AddString(g_nmea_port_combo, label);
        if (index == CB_ERR)
            break;
        if (ports[i].leo_bodnar && leo_selected < 0)
            leo_selected = index;
        if (preferred != nullptr && preferred[0] != L'\0' &&
            std::wcscmp(preferred, ports[i].name) == 0)
            selected = index;
    }
    if (selected < 0 && leo_selected >= 0)
        selected = leo_selected;
    if (selected < 0 && count > 0)
        selected = 0;
    if (selected >= 0)
        ComboBox_SetCurSel(g_nmea_port_combo, selected);
}

void nmea_set_connection_ui(bool connected, const wchar_t* status)
{
    g_nmea_ui_connected = connected;
    if (g_nmea_port_combo != nullptr)
        EnableWindow(g_nmea_port_combo, !connected);
    if (g_nmea_refresh_button != nullptr)
        EnableWindow(g_nmea_refresh_button, !connected);
    if (g_nmea_connect_button != nullptr)
    {
        SetWindowTextW(g_nmea_connect_button, connected ? L"Disconnect" : L"Connect");
        EnableWindow(g_nmea_connect_button, TRUE);
    }
    if (g_nmea_clear_button != nullptr)
        EnableWindow(g_nmea_clear_button, TRUE);
    if (g_nmea_status_label != nullptr && status != nullptr)
        SetWindowTextW(g_nmea_status_label, status);
    if (g_nmea_details_hwnd != nullptr)
        InvalidateRect(g_nmea_details_hwnd, nullptr, FALSE);
}

void nmea_connect_clicked()
{
    const wchar_t* port = nmea_selected_port_name();
    if (port == nullptr || port[0] == L'\0')
    {
        nmea_set_connection_ui(false, L"No COM port selected - click Refresh and choose a port.");
        return;
    }
    if (g_nmea_monitor.is_running())
        g_nmea_monitor.stop();
    NmeaMonitorOptions options;
    std::wcscpy(options.port, port);
    options.history = &g_nmea_history;
    if (!g_nmea_monitor.start(nmea_monitor_callback, nullptr, options))
    {
        nmea_set_connection_ui(false, L"Could not start the NMEA reader thread.");
        return;
    }
    save_nmea_settings(port);
    wchar_t message[160] = {};
    std::swprintf(message, 160, L"Connecting to %ls...", port);
    nmea_set_connection_ui(true, message);
}

void nmea_disconnect_clicked()
{
    g_nmea_monitor.stop();
    nmea_set_connection_ui(false,
        L"Disconnected. Choose a COM port and click Connect to resume monitoring.");
}

void format_nmea_age(uint64_t tick, uint64_t now, wchar_t* text, size_t capacity) noexcept
{
    if (text == nullptr || capacity == 0)
        return;
    if (tick == 0 || now < tick)
    {
        std::wcscpy(text, L"n/a");
        return;
    }
    std::swprintf(text, capacity, L"%.1f s ago", static_cast<double>(now - tick) / 1000.0);
}

void draw_nmea_stat_line(HDC dc, int x, int y, int width, const wchar_t* text,
                         HFONT font, COLORREF color)
{
    draw_gps_stat_line(dc, x, y, width, text, font, color);
}

// ---------------------------------------------------------------------------
// Chart helpers. All charts share the dark chart background, the small chart
// font and nice axis ranges, mirroring the GPSDO detail window's look.
// ---------------------------------------------------------------------------

// Nice axis range that does NOT force zero into the range (unlike
// chart_window::nice_axis_range); used for altitude drift and DOP where a
// zero baseline would waste half of the plot.
int nmea_nice_range(double data_low, double data_high, int target_divisions,
                    double& low, double& high, double& step)
{
    low = 0.0;
    high = 0.0;
    step = 0.0;
    if (!std::isfinite(data_low) || !std::isfinite(data_high) || data_high < data_low)
        return 0;
    if (data_high - data_low < 1e-12)
    {
        data_low -= 0.5;
        data_high += 0.5;
    }
    int target = target_divisions;
    if (target < 2)
        target = 2;
    for (;;)
    {
        const double raw = (data_high - data_low) / static_cast<double>(target);
        const double magnitude = std::pow(10.0, std::floor(std::log10(raw)));
        const double normalized = raw / magnitude;
        double multiplier = 10.0;
        if (normalized <= 1.0)
            multiplier = 1.0;
        else if (normalized <= 2.0)
            multiplier = 2.0;
        else if (normalized <= 2.5)
            multiplier = 2.5;
        else if (normalized <= 5.0)
            multiplier = 5.0;
        step = multiplier * magnitude;
        low = std::floor(data_low / step) * step;
        high = std::ceil(data_high / step) * step;
        if (high <= low)
            high = low + step;
        const int ticks = static_cast<int>(std::lround((high - low) / step)) + 1;
        if (ticks <= 10 || target <= 2)
            return ticks;
        --target;
    }
}

double nmea_percentile(const std::vector<double>& sorted, double fraction)
{
    if (sorted.empty())
        return 0.0;
    const double rank = fraction * static_cast<double>(sorted.size() - 1);
    const size_t lo = static_cast<size_t>(std::floor(rank));
    const size_t hi = static_cast<size_t>(std::ceil(rank));
    const double weight = rank - static_cast<double>(lo);
    return sorted[lo] * (1.0 - weight) + sorted[hi] * weight;
}

double nmea_median_of(std::vector<double> values)
{
    if (values.empty())
        return 0.0;
    std::sort(values.begin(), values.end());
    return nmea_percentile(values, 0.5);
}

void nmea_plot_background(HDC dc, const RECT& rect)
{
    HBRUSH brush = CreateSolidBrush(kColorChartBackground);
    FillRect(dc, &rect, brush);
    DeleteObject(brush);
}

void nmea_plot_frame(HDC dc, const RECT& rect)
{
    HPEN pen = CreatePen(PS_SOLID, 1, kColorGrid);
    const HGDIOBJ old_pen = SelectObject(dc, pen);
    const HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    Rectangle(dc, rect.left, rect.top, rect.right, rect.bottom);
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

int nmea_axis_decimals(double step)
{
    if (step >= 1.0 - 1e-9 && std::fabs(step - std::round(step)) < 1e-9)
        return 0;
    if (std::fabs(step * 10.0 - std::round(step * 10.0)) < 1e-9)
        return 1;
    return 2;
}

// Horizontal grid lines plus right-aligned value labels for [low, high].
void nmea_draw_y_grid(HDC dc, const RECT& plot, double low, double high,
                      double step, int ticks)
{
    if (ticks <= 0 || high <= low)
        return;
    const int decimals = nmea_axis_decimals(step);
    wchar_t label[24] = {};
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kColorChartText);
    for (int i = 0; i < ticks; ++i)
    {
        const double value = low + step * static_cast<double>(i);
        const int y = plot.bottom - static_cast<int>(std::lround(
            (value - low) / (high - low) * static_cast<double>(plot.bottom - plot.top)));
        if (i > 0 && i < ticks - 1)
        {
            HPEN pen = CreatePen(PS_SOLID, 1, kColorGrid);
            const HGDIOBJ old_pen = SelectObject(dc, pen);
            MoveToEx(dc, plot.left, y, nullptr);
            LineTo(dc, plot.right, y);
            SelectObject(dc, old_pen);
            DeleteObject(pen);
        }
        std::swprintf(label, 24, L"%.*f", decimals, value);
        RECT box{plot.left - DP(50), y - DP(8), plot.left - DP(4), y + DP(8)};
        DrawTextW(dc, label, -1, &box, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (low < 0.0 && high > 0.0)
    {
        const int zero_y = plot.bottom - static_cast<int>(std::lround(
            (0.0 - low) / (high - low) * static_cast<double>(plot.bottom - plot.top)));
        HPEN pen = CreatePen(PS_SOLID, 1, kColorZeroBaseline);
        const HGDIOBJ old_pen = SelectObject(dc, pen);
        MoveToEx(dc, plot.left, zero_y, nullptr);
        LineTo(dc, plot.right, zero_y);
        SelectObject(dc, old_pen);
        DeleteObject(pen);
    }
}

void nmea_format_seconds(double seconds, wchar_t* buffer, size_t capacity)
{
    if (buffer == nullptr || capacity == 0)
        return;
    if (seconds < 0.0)
        seconds = 0.0;
    const long long total = static_cast<long long>(seconds + 0.5);
    if (total < 3600)
        std::swprintf(buffer, capacity, L"%lld:%02lld", total / 60, total % 60);
    else
        std::swprintf(buffer, capacity, L"%lld:%02lld:%02lld",
                      total / 3600, (total % 3600) / 60, total % 60);
}

// Seven evenly spaced elapsed-time labels below a time plot.
void nmea_draw_x_time_labels(HDC dc, const RECT& plot, double t0, double t1)
{
    if (t1 <= t0)
        return;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kColorChartText);
    wchar_t label[32] = {};
    for (int i = 0; i <= 6; ++i)
    {
        const double t = t0 + (t1 - t0) * static_cast<double>(i) / 6.0;
        const int x = plot.left + static_cast<int>(std::lround(
            static_cast<double>(i) / 6.0 * static_cast<double>(plot.right - plot.left)));
        nmea_format_seconds(t - t0, label, 32);
        RECT box{x - DP(32), plot.bottom + DP(3), x + DP(32), plot.bottom + DP(18)};
        DrawTextW(dc, label, -1, &box, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    }
}

struct NmeaTimeAxis
{
    bool usable = false;
    double t0 = 0.0;
    double t1 = 1.0;
};

NmeaTimeAxis nmea_time_axis(const NmeaEpoch* epochs, int count)
{
    NmeaTimeAxis axis;
    if (count <= 0)
        return axis;
    axis.t0 = epochs[0].received_tick / 1000.0;
    axis.t1 = epochs[count - 1].received_tick / 1000.0;
    if (axis.t1 <= axis.t0)
        axis.t1 = axis.t0 + 1.0;
    axis.usable = true;
    return axis;
}

// Pixel x for every epoch on a shared time axis (clamped into the plot).
void nmea_compute_x_pixels(const NmeaEpoch* epochs, int count, int* xs, const RECT& plot,
                           const NmeaTimeAxis& axis)
{
    if (count <= 0)
        return;
    const double span = axis.t1 - axis.t0;
    const int width = plot.right - plot.left;
    for (int i = 0; i < count; ++i)
    {
        const double fraction = (epochs[i].received_tick / 1000.0 - axis.t0) / span;
        const int x = plot.left + static_cast<int>(std::lround(fraction * width));
        xs[i] = std::clamp(x, static_cast<int>(plot.left), static_cast<int>(plot.right));
    }
}

// Polyline through the valid samples; gaps break the line.
void nmea_draw_value_trace(HDC dc, const RECT& plot, const int* xs, const double* values,
                           const char* valid, int count, double low, double high,
                           COLORREF color)
{
    if (count <= 0 || high <= low)
        return;
    HPEN pen = CreatePen(PS_SOLID, 1, color);
    const HGDIOBJ old_pen = SelectObject(dc, pen);
    std::vector<POINT> run;
    run.reserve(256);
    for (int i = 0; i < count; ++i)
    {
        if (!valid[i])
        {
            if (run.size() > 1)
                Polyline(dc, run.data(), static_cast<int>(run.size()));
            run.clear();
            continue;
        }
        POINT point{xs[i], plot.bottom - static_cast<int>(std::lround(
            (values[i] - low) / (high - low) *
            static_cast<double>(plot.bottom - plot.top)))};
        run.push_back(point);
    }
    if (run.size() > 1)
        Polyline(dc, run.data(), static_cast<int>(run.size()));
    SelectObject(dc, old_pen);
    DeleteObject(pen);
}

void nmea_draw_text(HDC dc, int x, int y, const wchar_t* text, COLORREF color, HFONT font)
{
    const HGDIOBJ old_font = SelectObject(dc, font != nullptr ? font : g_font_chart);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    TextOutW(dc, x, y, text, static_cast<int>(std::wcslen(text)));
    SelectObject(dc, old_font);
}

void nmea_draw_text_right(HDC dc, const RECT& band, const wchar_t* text,
                          COLORREF color, HFONT font)
{
    const HGDIOBJ old_font = SelectObject(dc, font != nullptr ? font : g_font_chart);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, color);
    DrawTextW(dc, text, -1, const_cast<RECT*>(&band),
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old_font);
}

// Color chip plus label; advances the legend cursor in x.
void nmea_draw_legend_entry(HDC dc, int& x, int y, const wchar_t* text, COLORREF color)
{
    const HBRUSH brush = CreateSolidBrush(color);
    RECT chip{x, y + DP(2), x + DP(10), y + DP(12)};
    FillRect(dc, &chip, brush);
    DeleteObject(brush);
    const HGDIOBJ old_font = SelectObject(dc, g_font_chart);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kColorChartText);
    SIZE extent{};
    GetTextExtentPoint32W(dc, text, static_cast<int>(std::wcslen(text)), &extent);
    TextOutW(dc, x + DP(14), y, text, static_cast<int>(std::wcslen(text)));
    SelectObject(dc, old_font);
    x += DP(14) + extent.cx + DP(18);
}

// Index of the newest epoch that carries satellite samples, or -1.
int nmea_latest_sky_epoch(const NmeaEpoch* epochs, int count)
{
    for (int i = count - 1; i >= 0; --i)
    {
        if (epochs[i].satellite_count > 0)
            return i;
    }
    return -1;
}

// Blends a chart color toward the background (factor 0 = full color).
COLORREF nmea_fade_color(COLORREF color, double factor)
{
    if (factor <= 0.0)
        return color;
    if (factor >= 1.0)
        return kColorChartBackground;
    auto channel = [factor](int value, int target)
    {
        const int mixed = static_cast<int>(value * (1.0 - factor) + target * factor);
        return std::clamp(mixed, 0, 255);
    };
    return RGB(channel(GetRValue(color), GetRValue(kColorChartBackground)),
               channel(GetGValue(color), GetGValue(kColorChartBackground)),
               channel(GetBValue(color), GetBValue(kColorChartBackground)));
}

const COLORREF kNmeaLegendColors[7] = {
    kNmeaColorGp, kNmeaColorGl, kNmeaColorGa, kNmeaColorGb,
    kNmeaColorGi, kNmeaColorGq, kNmeaColorGn
};
const wchar_t* const kNmeaLegendNames[7] = {
    L"GPS", L"GLONASS", L"Galileo", L"BeiDou", L"IRNSS", L"QZSS", L"Combined"
};

// Constellation legend for the satellites of one epoch; returns the x cursor.
int nmea_draw_constellation_legend(HDC dc, int x, int y, const NmeaEpoch& epoch)
{
    bool seen[7] = {};
    const int sat_count = static_cast<int>(epoch.satellite_count);
    for (int s = 0; s < sat_count; ++s)
    {
        const int slot = nmea_talker_legend_slot(epoch.satellites[s].talker);
        if (slot >= 0)
            seen[slot] = true;
    }
    for (int slot = 0; slot < 7; ++slot)
    {
        if (seen[slot])
            nmea_draw_legend_entry(dc, x, y, kNmeaLegendNames[slot], kNmeaLegendColors[slot]);
    }
    return x;
}


// ---------------------------------------------------------------------------
// Chart 1: polar skyplot (azimuth vs elevation).
// ---------------------------------------------------------------------------
void draw_nmea_skyplot(HDC dc, const RECT& area)
{
    nmea_plot_background(dc, area);
    const int count = static_cast<int>(g_nmea_epoch_scratch.size());
    const NmeaEpoch* epochs = g_nmea_epoch_scratch.data();
    const int latest = nmea_latest_sky_epoch(epochs, count);
    nmea_draw_text(dc, area.left + DP(10), area.top + DP(8),
                   L"Polar skyplot - north up, 90 deg elevation at the centre",
                   kColorChartTitle, g_font_bold);
    if (latest < 0)
    {
        nmea_draw_text(dc, area.left + DP(10), area.top + DP(36),
                       L"Waiting for GSV satellite data...", kColorChartText, g_font_chart);
        return;
    }
    const NmeaEpoch& epoch = epochs[latest];
    const int sat_count = static_cast<int>(epoch.satellite_count);
    int used_total = 0;
    for (int s = 0; s < sat_count; ++s)
    {
        if (epoch.satellites[s].used_in_fix)
            ++used_total;
    }
    wchar_t summary[96] = {};
    std::swprintf(summary, 96, L"%d tracked  |  %d used in fix",
                  sat_count, used_total);
    RECT summary_band{area.right - DP(320), area.top + DP(6),
                      area.right - DP(10), area.top + DP(24)};
    nmea_draw_text_right(dc, summary_band, summary, kColorChartText, g_font_chart);

    const int top = area.top + DP(32);
    const int bottom = area.bottom - DP(40);
    const int side = std::min(static_cast<int>(area.right - area.left - DP(60)),
                              bottom - top);
    const int radius = std::max(DP(40), side / 2);
    const int cx = area.left + (area.right - area.left) / 2;
    const int cy = top + (bottom - top) / 2;

    // Rings at 0, 30 and 60 degrees elevation plus 30-degree spokes.
    HPEN grid_pen = CreatePen(PS_SOLID, 1, kColorGrid);
    const HGDIOBJ old_pen = SelectObject(dc, grid_pen);
    const HGDIOBJ old_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    for (int ring = 0; ring <= 2; ++ring)
    {
        const int r = radius - ring * (radius / 3);
        Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
    }
    for (int spoke = 0; spoke < 12; ++spoke)
    {
        const double angle = spoke * 30.0 * kNmeaPi / 180.0;
        MoveToEx(dc, cx, cy, nullptr);
        LineTo(dc, cx + static_cast<int>(std::lround(std::sin(angle) * radius)),
               cy - static_cast<int>(std::lround(std::cos(angle) * radius)));
    }
    SelectObject(dc, old_brush);
    SelectObject(dc, old_pen);
    DeleteObject(grid_pen);

    static const wchar_t* const directions[4] = { L"N", L"E", L"S", L"W" };
    for (int d = 0; d < 4; ++d)
    {
        const double angle = d * 90.0 * kNmeaPi / 180.0;
        const int lx = cx + static_cast<int>(std::lround(std::sin(angle) * (radius + DP(16))));
        const int ly = cy - static_cast<int>(std::lround(std::cos(angle) * (radius + DP(16))));
        RECT box{lx - DP(14), ly - DP(10), lx + DP(14), ly + DP(10)};
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, kColorChartTitle);
        DrawTextW(dc, directions[d], -1, &box,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    for (int ring = 1; ring <= 2; ++ring)
    {
        const double r = radius * (1.0 - static_cast<double>(ring) / 3.0);
        const double angle = 45.0 * kNmeaPi / 180.0;
        const int lx = cx + static_cast<int>(std::lround(std::sin(angle) * r));
        const int ly = cy - static_cast<int>(std::lround(std::cos(angle) * r));
        wchar_t label[8] = {};
        std::swprintf(label, 8, L"%d", ring * 30);
        RECT box{lx + DP(2), ly - DP(16), lx + DP(32), ly - DP(2)};
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, kColorChartText);
        DrawTextW(dc, label, -1, &box, DT_LEFT | DT_BOTTOM | DT_SINGLELINE | DT_NOPREFIX);
    }

    // Fading historical trails: up to 24 satellite-bearing epochs.
    int trail[24];
    int trail_count = 0;
    for (int i = latest; i >= 0 && trail_count < 24; --i)
    {
        if (epochs[i].satellite_count > 0)
            trail[trail_count++] = i;
    }
    for (int t = trail_count - 1; t >= 1; --t)
    {
        // trail[0] is the newest satellite-bearing epoch, so t is the age in
        // epochs: newer trails stay bright, older ones fade toward the
        // background.
        const int age = t;
        const double fade = static_cast<double>(age) / 24.0;
        const NmeaEpoch& trail_epoch = epochs[trail[t]];
        const int trail_sats = static_cast<int>(trail_epoch.satellite_count);
        for (int s = 0; s < trail_sats; ++s)
        {
            const NmeaSatelliteSample& sat = trail_epoch.satellites[s];
            if (sat.azimuth_deg < 0.0f || sat.elevation_deg < 0.0f)
                continue;
            const double elevation = std::min(90.0, static_cast<double>(sat.elevation_deg));
            const double azimuth = std::fmod(static_cast<double>(sat.azimuth_deg), 360.0);
            const double r = radius * (90.0 - elevation) / 90.0;
            const int x = cx + static_cast<int>(std::lround(
                std::sin(azimuth * kNmeaPi / 180.0) * r));
            const int y = cy - static_cast<int>(std::lround(
                std::cos(azimuth * kNmeaPi / 180.0) * r));
            const HBRUSH brush = CreateSolidBrush(
                nmea_fade_color(nmea_talker_color(sat.talker), fade));
            RECT dot{x - 1, y - 1, x + 2, y + 2};
            FillRect(dc, &dot, brush);
            DeleteObject(brush);
        }
    }

    // Current sky: solid + PRN label when used in the fix, hollow otherwise.
    for (int s = 0; s < sat_count; ++s)
    {
        const NmeaSatelliteSample& sat = epoch.satellites[s];
        if (sat.azimuth_deg < 0.0f || sat.elevation_deg < -1.0f)
            continue;
        const double elevation =
            std::max(0.0, std::min(90.0, static_cast<double>(sat.elevation_deg)));
        const double azimuth = std::fmod(static_cast<double>(sat.azimuth_deg), 360.0);
        const double r = radius * (90.0 - elevation) / 90.0;
        const int x = cx + static_cast<int>(std::lround(
            std::sin(azimuth * kNmeaPi / 180.0) * r));
        const int y = cy - static_cast<int>(std::lround(
            std::cos(azimuth * kNmeaPi / 180.0) * r));
        const COLORREF color = nmea_talker_color(sat.talker);
        if (sat.used_in_fix)
        {
            const HBRUSH brush = CreateSolidBrush(color);
            HPEN pen = CreatePen(PS_SOLID, 1, RGB(16, 16, 16));
            const HGDIOBJ saved_pen = SelectObject(dc, pen);
            const HGDIOBJ saved_brush = SelectObject(dc, brush);
            Ellipse(dc, x - DP(5), y - DP(5), x + DP(5), y + DP(5));
            SelectObject(dc, saved_brush);
            SelectObject(dc, saved_pen);
            DeleteObject(brush);
            DeleteObject(pen);
            wchar_t prn[8] = {};
            std::swprintf(prn, 8, L"%u", sat.prn);
            nmea_draw_text(dc, x + DP(7), y - DP(8), prn, color, g_font_chart);
        }
        else
        {
            HPEN pen = CreatePen(PS_SOLID, 1, color);
            const HGDIOBJ saved_pen = SelectObject(dc, pen);
            const HGDIOBJ saved_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Ellipse(dc, x - DP(4), y - DP(4), x + DP(4), y + DP(4));
            SelectObject(dc, saved_brush);
            SelectObject(dc, saved_pen);
            DeleteObject(pen);
        }
    }

    int legend_x = nmea_draw_constellation_legend(
        dc, area.left + DP(10), area.bottom - DP(26), epoch);
    nmea_draw_text(dc, legend_x + DP(6), area.bottom - DP(26),
                   L"filled = used in fix (GSA)   hollow = tracked only (GSV)",
                   kColorChartText, g_font_chart);
}

// ---------------------------------------------------------------------------
// Chart 2: C/N0 vs elevation scatter of the current sky.
// ---------------------------------------------------------------------------
void draw_nmea_cn0_plot(HDC dc, const RECT& area)
{
    nmea_plot_background(dc, area);
    const int count = static_cast<int>(g_nmea_epoch_scratch.size());
    const NmeaEpoch* epochs = g_nmea_epoch_scratch.data();
    const int latest = nmea_latest_sky_epoch(epochs, count);
    nmea_draw_text(dc, area.left + DP(10), area.top + DP(8),
                   L"C/N0 vs elevation - multipath and obstruction profile",
                   kColorChartTitle, g_font_bold);
    if (latest < 0)
    {
        nmea_draw_text(dc, area.left + DP(10), area.top + DP(36),
                       L"Waiting for GSV satellite data...", kColorChartText, g_font_chart);
        return;
    }
    const NmeaEpoch& epoch = epochs[latest];
    const int sat_count = static_cast<int>(epoch.satellite_count);
    const RECT plot{area.left + DP(56), area.top + DP(36),
                    area.right - DP(16), area.bottom - DP(64)};
    double max_snr = 0.0;
    bool any_snr = false;
    for (int s = 0; s < sat_count; ++s)
    {
        if (epoch.satellites[s].snr_dbhz >= 0.0f)
        {
            max_snr = std::max(max_snr, static_cast<double>(epoch.satellites[s].snr_dbhz));
            any_snr = true;
        }
    }
    double low = 0.0, high = 0.0, step = 0.0;
    const int ticks = nmea_nice_range(0.0, any_snr ? max_snr + 3.0 : 50.0, 5,
                                      low, high, step);
    nmea_plot_frame(dc, plot);
    nmea_draw_y_grid(dc, plot, low, high, step, ticks);

    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kColorChartText);
    for (int elev = 0; elev <= 90; elev += 15)
    {
        const int x = plot.left + static_cast<int>(std::lround(
            static_cast<double>(elev) / 90.0 *
            static_cast<double>(plot.right - plot.left)));
        if (elev > 0 && elev < 90)
        {
            HPEN pen = CreatePen(PS_SOLID, 1, kColorGrid);
            const HGDIOBJ saved_pen = SelectObject(dc, pen);
            MoveToEx(dc, x, plot.top, nullptr);
            LineTo(dc, x, plot.bottom);
            SelectObject(dc, saved_pen);
            DeleteObject(pen);
        }
        wchar_t label[8] = {};
        std::swprintf(label, 8, L"%d", elev);
        RECT box{x - DP(16), plot.bottom + DP(3), x + DP(16), plot.bottom + DP(18)};
        DrawTextW(dc, label, -1, &box, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    }
    RECT x_title{plot.left, plot.bottom + DP(20), plot.right, plot.bottom + DP(36)};
    DrawTextW(dc, L"elevation (deg)", -1, &x_title,
              DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    for (int s = 0; s < sat_count; ++s)
    {
        const NmeaSatelliteSample& sat = epoch.satellites[s];
        if (sat.snr_dbhz < 0.0f || sat.elevation_deg < 0.0f)
            continue;
        const double elevation =
            std::max(0.0, std::min(90.0, static_cast<double>(sat.elevation_deg)));
        const double snr = std::max(low, static_cast<double>(sat.snr_dbhz));
        const int x = plot.left + static_cast<int>(std::lround(
            elevation / 90.0 * static_cast<double>(plot.right - plot.left)));
        const int y = plot.bottom - static_cast<int>(std::lround(
            (snr - low) / (high - low) *
            static_cast<double>(plot.bottom - plot.top)));
        const COLORREF color = nmea_talker_color(sat.talker);
        if (sat.used_in_fix)
        {
            const HBRUSH brush = CreateSolidBrush(color);
            const HGDIOBJ saved_brush = SelectObject(dc, brush);
            Ellipse(dc, x - DP(4), y - DP(4), x + DP(4), y + DP(4));
            SelectObject(dc, saved_brush);
            DeleteObject(brush);
        }
        else
        {
            HPEN pen = CreatePen(PS_SOLID, 1, color);
            const HGDIOBJ saved_pen = SelectObject(dc, pen);
            const HGDIOBJ saved_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            Ellipse(dc, x - DP(3), y - DP(3), x + DP(3), y + DP(3));
            SelectObject(dc, saved_brush);
            SelectObject(dc, saved_pen);
            DeleteObject(pen);
        }
    }

    int legend_x = nmea_draw_constellation_legend(
        dc, area.left + DP(10), area.bottom - DP(24), epoch);
    nmea_draw_text(dc, legend_x + DP(6), area.bottom - DP(24),
                   L"filled = used in fix   dB-Hz carrier-to-noise density",
                   kColorChartText, g_font_chart);
}

// ---------------------------------------------------------------------------
// Chart 3: DOP plus satellites in view / used in fix over time.
// ---------------------------------------------------------------------------
void draw_nmea_dop_plot(HDC dc, const RECT& area)
{
    nmea_plot_background(dc, area);
    const int count = static_cast<int>(g_nmea_epoch_scratch.size());
    const NmeaEpoch* epochs = g_nmea_epoch_scratch.data();
    nmea_draw_text(dc, area.left + DP(10), area.top + DP(8),
                   L"DOP and satellite counts", kColorChartTitle, g_font_bold);
    if (count <= 0)
    {
        nmea_draw_text(dc, area.left + DP(10), area.top + DP(36),
                       L"Waiting for sealed RMC+GGA epochs...",
                       kColorChartText, g_font_chart);
        return;
    }
    const NmeaTimeAxis axis = nmea_time_axis(epochs, count);
    const int left = area.left + DP(56);
    const int right = area.right - DP(16);
    const int top = area.top + DP(34);
    const int bottom = area.bottom - DP(58);
    const int gap = DP(30);
    const int panel_height = std::max(DP(60), (bottom - top - gap) / 2);
    RECT dop_plot{left, top, right, top + panel_height};
    RECT sats_plot{left, top + panel_height + gap,
                   right, top + 2 * panel_height + gap};

    std::vector<int> xs(static_cast<size_t>(count));
    nmea_compute_x_pixels(epochs, count, xs.data(), dop_plot, axis);

    auto last_valid = [count](const std::vector<char>& valid)
    {
        for (int i = count - 1; i >= 0; --i)
        {
            if (valid[static_cast<size_t>(i)])
                return i;
        }
        return -1;
    };

    // --- DOP panel ---------------------------------------------------------
    std::vector<double> pdop(static_cast<size_t>(count));
    std::vector<double> hdop(static_cast<size_t>(count));
    std::vector<double> vdop(static_cast<size_t>(count));
    std::vector<char> pdop_ok(static_cast<size_t>(count), 0);
    std::vector<char> hdop_ok(static_cast<size_t>(count), 0);
    std::vector<char> vdop_ok(static_cast<size_t>(count), 0);
    double lo = std::numeric_limits<double>::infinity();
    double hi = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < count; ++i)
    {
        pdop_ok[static_cast<size_t>(i)] = epochs[i].has_pdop;
        hdop_ok[static_cast<size_t>(i)] = epochs[i].has_hdop;
        vdop_ok[static_cast<size_t>(i)] = epochs[i].has_vdop;
        pdop[static_cast<size_t>(i)] = epochs[i].has_pdop ? epochs[i].pdop : 0.0;
        hdop[static_cast<size_t>(i)] = epochs[i].has_hdop ? epochs[i].hdop : 0.0;
        vdop[static_cast<size_t>(i)] = epochs[i].has_vdop ? epochs[i].vdop : 0.0;
        if (pdop_ok[static_cast<size_t>(i)])
        {
            lo = std::min(lo, pdop[static_cast<size_t>(i)]);
            hi = std::max(hi, pdop[static_cast<size_t>(i)]);
        }
        if (hdop_ok[static_cast<size_t>(i)])
        {
            lo = std::min(lo, hdop[static_cast<size_t>(i)]);
            hi = std::max(hi, hdop[static_cast<size_t>(i)]);
        }
        if (vdop_ok[static_cast<size_t>(i)])
        {
            lo = std::min(lo, vdop[static_cast<size_t>(i)]);
            hi = std::max(hi, vdop[static_cast<size_t>(i)]);
        }
    }
    nmea_plot_frame(dc, dop_plot);
    if (lo > hi)
    {
        nmea_draw_text(dc, dop_plot.left + DP(10), dop_plot.top + DP(8),
                       L"No GSA PDOP/VDOP or GGA HDOP data yet",
                       kColorChartText, g_font_chart);
    }
    else
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nmea_nice_range(lo, hi, 4, low, high, step);
        nmea_draw_y_grid(dc, dop_plot, low, high, step, ticks);
        nmea_draw_value_trace(dc, dop_plot, xs.data(), pdop.data(),
                              pdop_ok.data(), count, low, high, RGB(255, 82, 82));
        nmea_draw_value_trace(dc, dop_plot, xs.data(), hdop.data(),
                              hdop_ok.data(), count, low, high, kColorAverage);
        nmea_draw_value_trace(dc, dop_plot, xs.data(), vdop.data(),
                              vdop_ok.data(), count, low, high, kColorDelta);
        const int pdop_last = last_valid(pdop_ok);
        const int hdop_last = last_valid(hdop_ok);
        const int vdop_last = last_valid(vdop_ok);
        int lx = dop_plot.left + DP(8);
        wchar_t entry[64] = {};
        if (pdop_last >= 0)
        {
            std::swprintf(entry, 64, L"PDOP %.2f", pdop[static_cast<size_t>(pdop_last)]);
            nmea_draw_text(dc, lx, dop_plot.top + DP(5), entry, RGB(255, 82, 82), g_font_chart);
            lx += DP(92);
        }
        if (hdop_last >= 0)
        {
            std::swprintf(entry, 64, L"HDOP %.2f", hdop[static_cast<size_t>(hdop_last)]);
            nmea_draw_text(dc, lx, dop_plot.top + DP(5), entry, kColorAverage, g_font_chart);
            lx += DP(92);
        }
        if (vdop_last >= 0)
        {
            std::swprintf(entry, 64, L"VDOP %.2f", vdop[static_cast<size_t>(vdop_last)]);
            nmea_draw_text(dc, lx, dop_plot.top + DP(5), entry, kColorDelta, g_font_chart);
        }
    }

    // --- Satellites panel ---------------------------------------------------
    std::vector<double> in_view(static_cast<size_t>(count));
    std::vector<double> used(static_cast<size_t>(count));
    std::vector<char> in_view_ok(static_cast<size_t>(count), 0);
    double slo = std::numeric_limits<double>::infinity();
    double shi = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < count; ++i)
    {
        in_view[static_cast<size_t>(i)] = static_cast<double>(epochs[i].sats_in_view);
        in_view_ok[static_cast<size_t>(i)] = epochs[i].sats_in_view > 0;
        used[static_cast<size_t>(i)] = static_cast<double>(epochs[i].sats_used);
        if (epochs[i].sats_in_view > 0)
        {
            slo = std::min(slo, in_view[static_cast<size_t>(i)]);
            shi = std::max(shi, in_view[static_cast<size_t>(i)]);
        }
        slo = std::min(slo, used[static_cast<size_t>(i)]);
        shi = std::max(shi, used[static_cast<size_t>(i)]);
    }
    nmea_plot_frame(dc, sats_plot);
    if (slo > shi)
    {
        nmea_draw_text(dc, sats_plot.left + DP(10), sats_plot.top + DP(8),
                       L"No satellite count data yet", kColorChartText, g_font_chart);
    }
    else
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nmea_nice_range(0.0, shi + 1.0, 4, low, high, step);
        nmea_draw_y_grid(dc, sats_plot, low, high, step, ticks);
        nmea_draw_value_trace(dc, sats_plot, xs.data(), in_view.data(),
                              in_view_ok.data(), count, low, high, kNmeaColorGp);
        std::vector<char> used_ok(static_cast<size_t>(count), 1);
        nmea_draw_value_trace(dc, sats_plot, xs.data(), used.data(),
                              used_ok.data(), count, low, high, kColorDelta);
        const int in_view_last = last_valid(in_view_ok);
        int lx = sats_plot.left + DP(8);
        wchar_t entry[64] = {};
        if (in_view_last >= 0)
        {
            std::swprintf(entry, 64, L"In view %.0f", in_view[static_cast<size_t>(in_view_last)]);
            nmea_draw_text(dc, lx, sats_plot.top + DP(5), entry, kNmeaColorGp, g_font_chart);
            lx += DP(92);
        }
        std::swprintf(entry, 64, L"Used %.0f",
                      static_cast<double>(epochs[count - 1].sats_used));
        nmea_draw_text(dc, lx, sats_plot.top + DP(5), entry, kColorDelta, g_font_chart);
    }
    nmea_draw_x_time_labels(dc, sats_plot, axis.t0, axis.t1);
}


// ---------------------------------------------------------------------------
// Chart 4: stationary position scatter (ENU around the rolling median) with
// CEP50/R95 circles, paired with an altitude drift time series.
// ---------------------------------------------------------------------------
void draw_nmea_position_plot(HDC dc, const RECT& area)
{
    nmea_plot_background(dc, area);
    const int count = static_cast<int>(g_nmea_epoch_scratch.size());
    const NmeaEpoch* epochs = g_nmea_epoch_scratch.data();
    nmea_draw_text(dc, area.left + DP(10), area.top + DP(8),
                   L"Stationary position scatter (ENU) and altitude drift",
                   kColorChartTitle, g_font_bold);
    if (count <= 0)
    {
        nmea_draw_text(dc, area.left + DP(10), area.top + DP(36),
                       L"Waiting for sealed RMC+GGA epochs...",
                       kColorChartText, g_font_chart);
        return;
    }

    std::vector<double> lats;
    std::vector<double> lons;
    lats.reserve(static_cast<size_t>(count));
    lons.reserve(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i)
    {
        if (epochs[i].has_position)
        {
            lats.push_back(epochs[i].latitude_deg);
            lons.push_back(epochs[i].longitude_deg);
        }
    }
    if (lats.empty())
    {
        nmea_draw_text(dc, area.left + DP(10), area.top + DP(36),
                       L"Waiting for position fixes...", kColorChartText, g_font_chart);
        return;
    }
    const double lat0 = nmea_median_of(lats);
    const double lon0 = nmea_median_of(lons);
    const double lat_rad = lat0 * kNmeaPi / 180.0;
    const double meters_per_deg_lat =
        111132.92 - 559.82 * std::cos(2.0 * lat_rad) + 1.175 * std::cos(4.0 * lat_rad);
    const double meters_per_deg_lon =
        111412.84 * std::cos(lat_rad) - 93.5 * std::cos(3.0 * lat_rad) +
        0.118 * std::cos(5.0 * lat_rad);

    std::vector<double> norths(static_cast<size_t>(count));
    std::vector<double> easts(static_cast<size_t>(count));
    std::vector<char> has_pos(static_cast<size_t>(count), 0);
    std::vector<double> radii;
    radii.reserve(lats.size());
    for (int i = 0; i < count; ++i)
    {
        has_pos[static_cast<size_t>(i)] = epochs[i].has_position;
        if (!epochs[i].has_position)
            continue;
        norths[static_cast<size_t>(i)] =
            (epochs[i].latitude_deg - lat0) * meters_per_deg_lat;
        easts[static_cast<size_t>(i)] =
            (epochs[i].longitude_deg - lon0) * meters_per_deg_lon;
        radii.push_back(std::hypot(norths[static_cast<size_t>(i)],
                                   easts[static_cast<size_t>(i)]));
    }
    std::sort(radii.begin(), radii.end());
    const double cep50 = nmea_percentile(radii, 0.50);
    const double r95 = nmea_percentile(radii, 0.95);

    // Layout: square ENU scatter on the left, altitude drift on the right.
    const int top = area.top + DP(34);
    const int bottom = area.bottom - DP(44);
    const int left = area.left + DP(56);
    const int avail_h = bottom - top;
    const int scatter_w = std::max(DP(120),
                                   static_cast<int>(area.right - DP(16) - left) * 2 / 5);
    const int side = std::max(DP(80), std::min(scatter_w, avail_h));
    RECT scatter{left, top, left + side, top + side};
    double low = 0.0, high = 1.0, step = 0.0;
    const int ticks = nmea_nice_range(
        -std::max(r95 * 1.3, 2.0), std::max(r95 * 1.3, 2.0), 4, low, high, step);
    nmea_plot_frame(dc, scatter);
    nmea_draw_y_grid(dc, scatter, low, high, step, ticks);

    const int cx = (scatter.left + scatter.right) / 2;
    const int cy = (scatter.top + scatter.bottom) / 2;
    const double half = static_cast<double>(side) / 2.0;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kColorChartText);
    for (int k = 0; k < ticks; ++k)
    {
        const double value = low + step * static_cast<double>(k);
        const int x = cx + static_cast<int>(std::lround(value / high * half));
        if (std::fabs(value) > 1e-9)
        {
            HPEN pen = CreatePen(PS_SOLID, 1, kColorGrid);
            const HGDIOBJ saved_pen = SelectObject(dc, pen);
            MoveToEx(dc, x, scatter.top, nullptr);
            LineTo(dc, x, scatter.bottom);
            SelectObject(dc, saved_pen);
            DeleteObject(pen);
        }
        wchar_t label[24] = {};
        std::swprintf(label, 24, L"%d", static_cast<int>(std::lround(value)));
        RECT box{x - DP(24), scatter.bottom + DP(3), x + DP(24), scatter.bottom + DP(18)};
        DrawTextW(dc, label, -1, &box, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    }
    RECT n_title{scatter.left - DP(52), scatter.top, scatter.left - DP(4),
                 scatter.top + DP(16)};
    DrawTextW(dc, L"N (m)", -1, &n_title, DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
    RECT e_title{scatter.left, scatter.bottom + DP(20), scatter.right,
                 scatter.bottom + DP(36)};
    DrawTextW(dc, L"E (m)", -1, &e_title, DT_CENTER | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    // Median crosshair.
    {
        HPEN pen = CreatePen(PS_SOLID, 1, kColorZeroBaseline);
        const HGDIOBJ saved_pen = SelectObject(dc, pen);
        MoveToEx(dc, cx - DP(6), cy, nullptr);
        LineTo(dc, cx + DP(6), cy);
        MoveToEx(dc, cx, cy - DP(6), nullptr);
        LineTo(dc, cx, cy + DP(6));
        SelectObject(dc, saved_pen);
        DeleteObject(pen);
    }

    // CEP50 / R95 circles.
    auto draw_circle = [&](double meters, COLORREF color, const wchar_t* label)
    {
        const int r = static_cast<int>(std::lround(meters / high * half));
        if (r <= DP(2))
            return;
        HPEN pen = CreatePen(PS_DOT, 1, color);
        const HGDIOBJ saved_pen = SelectObject(dc, pen);
        const HGDIOBJ saved_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Ellipse(dc, cx - r, cy - r, cx + r, cy + r);
        SelectObject(dc, saved_brush);
        SelectObject(dc, saved_pen);
        DeleteObject(pen);
        wchar_t text[48] = {};
        std::swprintf(text, 48, L"%s %.1f m", label, meters);
        nmea_draw_text(dc, cx + DP(4), cy - r - DP(15), text, color, g_font_chart);
    };
    draw_circle(cep50, kColorAverage, L"CEP50");
    draw_circle(r95, RGB(255, 82, 82), L"R95");

    // Fix points, faded by age (oldest first).
    int pos_count = 0;
    for (int i = 0; i < count; ++i)
    {
        if (has_pos[static_cast<size_t>(i)])
            ++pos_count;
    }
    int pos_seen = 0;
    for (int i = 0; i < count; ++i)
    {
        if (!has_pos[static_cast<size_t>(i)])
            continue;
        const double age_fraction = pos_count > 1
            ? static_cast<double>(pos_count - 1 - pos_seen) /
                  static_cast<double>(pos_count - 1)
            : 0.0;
        const int x = cx + static_cast<int>(std::lround(
            easts[static_cast<size_t>(i)] / high * half));
        const int y = cy - static_cast<int>(std::lround(
            norths[static_cast<size_t>(i)] / high * half));
        const HBRUSH brush = CreateSolidBrush(
            nmea_fade_color(kNmeaColorGp, 0.7 * age_fraction));
        RECT dot{x - 1, y - 1, x + 2, y + 2};
        FillRect(dc, &dot, brush);
        DeleteObject(brush);
        ++pos_seen;
    }

    // Altitude drift panel.
    RECT alt{scatter.right + DP(46), top, area.right - DP(16), top + side};
    if (alt.right - alt.left > DP(80))
    {
        nmea_draw_text(dc, alt.left, alt.top - DP(18), L"Altitude drift (m MSL)",
                       kColorChartTitle, g_font_chart);
        std::vector<double> altitude(static_cast<size_t>(count));
        std::vector<char> altitude_ok(static_cast<size_t>(count), 0);
        double alo = std::numeric_limits<double>::infinity();
        double ahi = -std::numeric_limits<double>::infinity();
        for (int i = 0; i < count; ++i)
        {
            altitude_ok[static_cast<size_t>(i)] = epochs[i].has_altitude;
            altitude[static_cast<size_t>(i)] = epochs[i].altitude_msl_m;
            if (epochs[i].has_altitude)
            {
                alo = std::min(alo, altitude[static_cast<size_t>(i)]);
                ahi = std::max(ahi, altitude[static_cast<size_t>(i)]);
            }
        }
        nmea_plot_frame(dc, alt);
        if (alo > ahi)
        {
            nmea_draw_text(dc, alt.left + DP(10), alt.top + DP(8),
                           L"No altitude data yet", kColorChartText, g_font_chart);
        }
        else
        {
            std::vector<int> alt_xs(static_cast<size_t>(count));
            nmea_compute_x_pixels(epochs, count, alt_xs.data(), alt,
                                  nmea_time_axis(epochs, count));
            double a_low = 0.0, a_high = 0.0, a_step = 0.0;
            const int a_ticks = nmea_nice_range(alo, ahi, 5, a_low, a_high, a_step);
            nmea_draw_y_grid(dc, alt, a_low, a_high, a_step, a_ticks);
            nmea_draw_value_trace(dc, alt, alt_xs.data(), altitude.data(),
                                  altitude_ok.data(), count, a_low, a_high,
                                  kColorAverage);
            wchar_t span[96] = {};
            std::swprintf(span, 96, L"span %.1f m", ahi - alo);
            RECT band{alt.left, alt.top + DP(4), alt.right - DP(6), alt.top + DP(20)};
            nmea_draw_text_right(dc, band, span, kColorChartText, g_font_chart);
        }
    }

    wchar_t stats[256] = {};
    std::swprintf(stats, 256,
                  L"median %.6f, %.6f   |   CEP50 %.1f m   R95 %.1f m   |   %d fixes",
                  lat0, lon0, cep50, r95, pos_count);
    RECT stats_band{area.left + DP(10), area.bottom - DP(30),
                    area.right - DP(10), area.bottom - DP(12)};
    nmea_draw_text(dc, stats_band.left, stats_band.top, stats, kColorChartText, g_font_chart);
}

// ---------------------------------------------------------------------------
// Chart 5: USB serial arrival latency and VTG ground speed over time.
// ---------------------------------------------------------------------------
void draw_nmea_latency_plot(HDC dc, const RECT& area)
{
    nmea_plot_background(dc, area);
    const int count = static_cast<int>(g_nmea_epoch_scratch.size());
    const NmeaEpoch* epochs = g_nmea_epoch_scratch.data();
    nmea_draw_text(dc, area.left + DP(10), area.top + DP(8),
                   L"USB serial arrival latency and ground speed",
                   kColorChartTitle, g_font_bold);
    if (count <= 0)
    {
        nmea_draw_text(dc, area.left + DP(10), area.top + DP(36),
                       L"Waiting for sealed RMC+GGA epochs...",
                       kColorChartText, g_font_chart);
        return;
    }
    const NmeaTimeAxis axis = nmea_time_axis(epochs, count);
    const int left = area.left + DP(56);
    const int right = area.right - DP(16);
    const int top = area.top + DP(34);
    const int bottom = area.bottom - DP(58);
    const int gap = DP(30);
    const int panel_height = std::max(DP(60), (bottom - top - gap) / 2);
    RECT offset_plot{left, top, right, top + panel_height};
    RECT speed_plot{left, top + panel_height + gap,
                    right, top + 2 * panel_height + gap};

    std::vector<int> xs(static_cast<size_t>(count));
    nmea_compute_x_pixels(epochs, count, xs.data(), offset_plot, axis);

    // --- Arrival offset panel ------------------------------------------------
    std::vector<double> offset(static_cast<size_t>(count));
    std::vector<char> offset_ok(static_cast<size_t>(count), 0);
    std::vector<double> offset_values;
    double lo = std::numeric_limits<double>::infinity();
    double hi = -std::numeric_limits<double>::infinity();
    for (int i = 0; i < count; ++i)
    {
        offset_ok[static_cast<size_t>(i)] = epochs[i].has_offset;
        offset[static_cast<size_t>(i)] = epochs[i].serial_arrival_offset_ms;
        if (epochs[i].has_offset)
        {
            lo = std::min(lo, offset[static_cast<size_t>(i)]);
            hi = std::max(hi, offset[static_cast<size_t>(i)]);
            offset_values.push_back(offset[static_cast<size_t>(i)]);
        }
    }
    nmea_plot_frame(dc, offset_plot);
    if (lo > hi)
    {
        nmea_draw_text(dc, offset_plot.left + DP(10), offset_plot.top + DP(8),
                       L"No arrival offsets yet", kColorChartText, g_font_chart);
    }
    else
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nmea_nice_range(std::min(0.0, lo), std::max(0.0, hi),
                                          4, low, high, step);
        nmea_draw_y_grid(dc, offset_plot, low, high, step, ticks);
        nmea_draw_value_trace(dc, offset_plot, xs.data(), offset.data(),
                              offset_ok.data(), count, low, high,
                              RGB(38, 198, 218));
        double max_abs = 0.0;
        for (double value : offset_values)
            max_abs = std::max(max_abs, std::fabs(value));
        wchar_t entry[160] = {};
        std::swprintf(entry, 160, L"last %+.1f ms   median %+.1f ms   max |%+.1f| ms",
                      offset[static_cast<size_t>(count - 1)],
                      nmea_median_of(offset_values), max_abs);
        nmea_draw_text(dc, offset_plot.left + DP(8), offset_plot.top + DP(5),
                       entry, RGB(38, 198, 218), g_font_chart);
    }

    // --- Ground speed panel ---------------------------------------------------
    std::vector<double> speed(static_cast<size_t>(count));
    std::vector<char> speed_ok(static_cast<size_t>(count), 0);
    double slo = 0.0;
    bool any_speed = false;
    for (int i = 0; i < count; ++i)
    {
        speed_ok[static_cast<size_t>(i)] = epochs[i].has_speed;
        speed[static_cast<size_t>(i)] = epochs[i].speed_knots;
        if (epochs[i].has_speed)
        {
            slo = std::max(slo, speed[static_cast<size_t>(i)]);
            any_speed = true;
        }
    }
    nmea_plot_frame(dc, speed_plot);
    if (!any_speed)
    {
        nmea_draw_text(dc, speed_plot.left + DP(10), speed_plot.top + DP(8),
                       L"No VTG speed data yet - stationary position walk shows as 0 kn",
                       kColorChartText, g_font_chart);
    }
    else
    {
        double low = 0.0, high = 0.0, step = 0.0;
        const int ticks = nmea_nice_range(0.0, slo + 0.25, 4, low, high, step);
        nmea_draw_y_grid(dc, speed_plot, low, high, step, ticks);
        nmea_draw_value_trace(dc, speed_plot, xs.data(), speed.data(),
                              speed_ok.data(), count, low, high, kColorDelta);
        wchar_t entry[96] = {};
        std::swprintf(entry, 96, L"speed %.2f kn", speed[static_cast<size_t>(count - 1)]);
        nmea_draw_text(dc, speed_plot.left + DP(8), speed_plot.top + DP(5),
                       entry, kColorDelta, g_font_chart);
    }
    nmea_draw_x_time_labels(dc, speed_plot, axis.t0, axis.t1);
}


// ---------------------------------------------------------------------------
// Stats page (tab 0): sentence-level status text, extended with GSA/VTG/GSV
// and history depth. Drawn inside the chart area of the NMEA window.
// ---------------------------------------------------------------------------
void draw_nmea_stats_page(HDC dc, const RECT& area)
{
    RECT client{area.left, area.top, area.right, area.bottom};
    FillRect(dc, &client, g_bg_brush);
    const int margin = DP(14);
    const int gap = DP(8);
    const int top = area.top + DP(12);
    RECT main_panel{area.left + margin, top, area.right - margin,
                    top + DP(262)};
    draw_panel(dc, main_panel.left, main_panel.top,
               main_panel.right - main_panel.left, main_panel.bottom - main_panel.top);
    const int x = main_panel.left + DP(12);
    const int line_width = main_panel.right - main_panel.left - DP(24);
    const int line_height = DP(20);
    const int y0 = main_panel.top + DP(9);
    wchar_t line[640] = {};
    const NmeaState& state = g_nmea_state;
    const uint64_t now_tick = GetTickCount64();

    if (!state.connected)
    {
        draw_nmea_stat_line(dc, x, y0, line_width,
                            L"NMEA 0183 stats: manual COM port monitoring",
                            g_font_bold, kColorWait);
        draw_nmea_stat_line(dc, x, y0 + line_height, line_width,
                            state.message[0] != L'\0' ? state.message
                            : L"Choose a COM port above and click Connect to start reading NMEA sentences.",
                            g_font_ui, kColorMuted);
        draw_nmea_stat_line(dc, x, y0 + 2 * line_height, line_width,
                            L"The Leo Bodnar Mini (firmware v1.20+) exposes a USB CDC serial port (usbser.sys) next to its HID interface; Refresh lists every present COM port.",
                            g_font_ui, kColorText);
        draw_nmea_stat_line(dc, x, y0 + 3 * line_height, line_width,
                            L"Monitoring is strictly read-only: the UBX HID / TIM-TP clock path is never touched, and unplugging the device simply returns to this state.",
                            g_font_ui, kColorText);
    }
    else if (!state.streaming)
    {
        std::swprintf(line, 640, L"NMEA 0183 stats: %ls opened, waiting for data", state.port_name);
        draw_nmea_stat_line(dc, x, y0, line_width, line, g_font_bold, kColorWait);
        draw_nmea_stat_line(dc, x, y0 + line_height, line_width,
                            state.message[0] != L'\0' ? state.message
                            : L"The COM port is open. Waiting for an NMEA 0183 sentence...",
                            g_font_ui, kColorText);
        wchar_t age[40] = {};
        format_nmea_age(state.last_sentence_tick, now_tick, age, 40);
        std::swprintf(line, 640, L"Last complete sentence: %ls   |   accepted %llu   checksum errors %llu"
                      L"   malformed %llu", age,
                      static_cast<unsigned long long>(state.accepted_sentences),
                      static_cast<unsigned long long>(state.checksum_errors),
                      static_cast<unsigned long long>(state.malformed));
        draw_nmea_stat_line(dc, x, y0 + 2 * line_height, line_width, line, g_font_ui, kColorText);
        draw_nmea_stat_line(dc, x, y0 + 3 * line_height, line_width,
                            L"The port is open, but no complete NMEA sentence is currently arriving.",
                            g_font_ui, kColorMuted);
        draw_nmea_stat_line(dc, x, y0 + 4 * line_height, line_width,
                            L"Check that the receiver is outputting NMEA on this serial port and that no other program owns the COM port.",
                            g_font_ui, kColorMuted);
    }
    else
    {
        wchar_t talker_wide[3] = {static_cast<wchar_t>(state.talker[0]),
                                   static_cast<wchar_t>(state.talker[1]), L'\0'};
        wchar_t talker_label[80] = L"no selected talker yet";
        if (state.talker[0] != L'\0')
            std::swprintf(talker_label, 80, L"%ls (%ls)", talker_wide,
                          nmea_talker_name(state.talker));
        wchar_t age[40] = {};
        format_nmea_age(state.last_sentence_tick, now_tick, age, 40);
        std::swprintf(line, 640, L"NMEA 0183 via %ls  |  %ls  |  last sentence %ls",
                      state.port_name, talker_label, age);
        draw_nmea_stat_line(dc, x, y0, line_width, line, g_font_bold, kColorOk);

        if (state.rmc_valid)
        {
            wchar_t status_w[2] = {static_cast<wchar_t>(state.rmc_status), L'\0'};
            wchar_t mode_w[2] = {static_cast<wchar_t>(state.rmc_mode), L'\0'};
            if (state.rmc_mode != 0)
                std::swprintf(line, 640, L"RMC status %ls valid - mode %ls (%ls) - UTC accepted",
                              status_w, mode_w, nmea_mode_text(state.rmc_mode));
            else
                std::swprintf(line, 640, L"RMC status %ls valid - legacy sentence without mode indicator - UTC accepted",
                              status_w);
            draw_nmea_stat_line(dc, x, y0 + line_height, line_width, line, g_font_ui, kColorText);
            wchar_t utc[64] = {};
            format_utc_full(state.rmc_utc_unix_ns, utc, 64);
            std::swprintf(line, 640, L"UTC %ls from RMC (UTC date plus time; never used for clock sync)", utc);
            draw_nmea_stat_line(dc, x, y0 + 2 * line_height, line_width, line, g_font_ui, kColorText);
        }
        else if (state.rmc_seen)
        {
            wchar_t status_w[2] = {static_cast<wchar_t>(state.rmc_status), L'\0'};
            if (state.rmc_status == 'V')
                std::swprintf(line, 640, L"RMC status %ls (void) - fix not usable - UTC rejected", status_w);
            else
                std::swprintf(line, 640, L"RMC status %ls is not currently valid - stale or rejected (date, time, position, mode) - UTC rejected",
                              status_w);
            draw_nmea_stat_line(dc, x, y0 + line_height, line_width, line, g_font_bold, kColorError);
            draw_nmea_stat_line(dc, x, y0 + 2 * line_height, line_width,
                                L"UTC unavailable: an RMC status A sentence with valid date, time, position and mode is required.",
                                g_font_ui, kColorMuted);
        }
        else
        {
            draw_nmea_stat_line(dc, x, y0 + line_height, line_width,
                                L"RMC not received yet - UTC unavailable", g_font_bold, kColorWait);
            draw_nmea_stat_line(dc, x, y0 + 2 * line_height, line_width,
                                L"GGA alone supplies time-of-day but no date, so it cannot produce an absolute UTC epoch.",
                                g_font_ui, kColorMuted);
        }

        if (state.gga_seen)
        {
            wchar_t hdop_text[32] = L"n/a";
            if (state.has_hdop)
                std::swprintf(hdop_text, 32, L"%.2f", state.hdop);
            const wchar_t* gga_note = !state.gga_valid ? L"not currently valid (stale or rejected quality/position)"
                : state.gga_matches_rmc ? L"matches the current RMC second"
                : L"not matched to the current RMC second";
            std::swprintf(line, 640, L"GGA quality %u (%ls), %u satellites used, HDOP %ls - %ls",
                          state.gga_quality, nmea_quality_text(state.gga_quality),
                          state.gga_satellites, hdop_text, gga_note);
            draw_nmea_stat_line(dc, x, y0 + 3 * line_height, line_width, line, g_font_ui,
                                (state.gga_valid && state.gga_matches_rmc) ? kColorText : kColorMuted);
        }
        else
        {
            draw_nmea_stat_line(dc, x, y0 + 3 * line_height, line_width,
                                L"GGA not received", g_font_ui, kColorMuted);
        }

        const bool current_gga = state.gga_valid && state.gga_matches_rmc;
        if (current_gga && state.has_gga_position)
        {
            std::swprintf(line, 640, L"GGA position: latitude %.6f deg, longitude %.6f deg",
                          state.latitude_deg, state.longitude_deg);
        }
        else
        {
            std::wcscpy(line, L"GGA position: waiting for a valid GGA matched to the current RMC second");
        }
        draw_nmea_stat_line(dc, x, y0 + 4 * line_height, line_width, line, g_font_ui,
                            current_gga ? kColorText : kColorMuted);

        if (current_gga && state.has_gga_altitude)
        {
            if (state.has_geoid_separation)
                std::swprintf(line, 640, L"GGA altitude %.1f m MSL, geoid separation %.1f m",
                              state.altitude_m, state.geoid_separation_m);
            else
                std::swprintf(line, 640, L"GGA altitude %.1f m MSL, geoid separation n/a",
                              state.altitude_m);
        }
        else
        {
            std::wcscpy(line, L"GGA altitude / geoid separation: n/a");
        }
        draw_nmea_stat_line(dc, x, y0 + 5 * line_height, line_width, line, g_font_ui,
                            current_gga ? kColorText : kColorMuted);

        if (state.rmc_valid)
        {
            std::swprintf(line, 640,
                          L"RMC timestamp - PC at receipt: %+.1f ms last, %+.1f ms median of %u samples (arrival estimate only)",
                          state.receipt_offset_ms, state.receipt_median_ms, state.receipt_samples);
        }
        else
        {
            std::wcscpy(line, L"RMC timestamp - PC at receipt: waiting for a valid RMC");
        }
        draw_nmea_stat_line(dc, x, y0 + 6 * line_height, line_width, line, g_font_ui,
                            state.rmc_valid ? kColorText : kColorMuted);

        if (state.has_gsa)
        {
            wchar_t pdop_text[32] = L"n/a";
            wchar_t vdop_text[32] = L"n/a";
            if (state.has_gsa_pdop)
                std::swprintf(pdop_text, 32, L"%.2f", state.gsa_pdop);
            if (state.has_gsa_vdop)
                std::swprintf(vdop_text, 32, L"%.2f", state.gsa_vdop);
            const wchar_t* fix_text = state.gsa_fix_mode == 3 ? L"3D fix"
                : state.gsa_fix_mode == 2 ? L"2D fix"
                : state.gsa_fix_mode == 1 ? L"no fix" : L"fix mode n/a";
            std::swprintf(line, 640, L"GSA %ls - PDOP %ls - VDOP %ls",
                          fix_text, pdop_text, vdop_text);
            draw_nmea_stat_line(dc, x, y0 + 7 * line_height, line_width, line, g_font_ui, kColorText);
        }
        else
        {
            draw_nmea_stat_line(dc, x, y0 + 7 * line_height, line_width,
                                L"GSA not received - DOP unavailable", g_font_ui, kColorMuted);
        }

        if (state.has_vtg && state.has_speed_knots)
        {
            if (state.has_course_true)
                std::swprintf(line, 640, L"VTG ground speed %.2f kn - course %.1f deg true",
                              state.speed_knots, state.course_true_deg);
            else
                std::swprintf(line, 640, L"VTG ground speed %.2f kn", state.speed_knots);
            draw_nmea_stat_line(dc, x, y0 + 8 * line_height, line_width, line, g_font_ui, kColorText);
        }
        else
        {
            draw_nmea_stat_line(dc, x, y0 + 8 * line_height, line_width,
                                L"VTG not received - ground speed unavailable",
                                g_font_ui, kColorMuted);
        }

        std::swprintf(line, 640,
                      L"Satellites in view (GSV): %u   |   sealed epochs: %d of %d history slots",
                      state.sats_in_view, g_nmea_history.size(), NMEA_HISTORY_CAPACITY);
        draw_nmea_stat_line(dc, x, y0 + 9 * line_height, line_width, line, g_font_ui, kColorText);

        std::swprintf(line, 640,
                      L"Accepted %llu  |  checksum errors %llu  |  malformed %llu  |  ignored talkers %llu  |  invalid data %llu",
                      static_cast<unsigned long long>(state.accepted_sentences),
                      static_cast<unsigned long long>(state.checksum_errors),
                      static_cast<unsigned long long>(state.malformed),
                      static_cast<unsigned long long>(state.ignored_talkers),
                      static_cast<unsigned long long>(state.invalid_data));
        draw_nmea_stat_line(dc, x, y0 + 10 * line_height, line_width, line, g_font_ui, kColorText);

        wchar_t counts[640] = L"Sentence types:";
        static const NmeaKind order[] = {NmeaKind::RMC, NmeaKind::GGA, NmeaKind::ZDA,
            NmeaKind::GLL, NmeaKind::VTG, NmeaKind::GSA, NmeaKind::GSV, NmeaKind::Other};
        for (NmeaKind kind : order)
        {
            wchar_t part[64] = {};
            std::swprintf(part, 64, L"   %ls %llu", nmea_kind_name(kind),
                          static_cast<unsigned long long>(state.kind_counts[static_cast<unsigned>(kind)]));
            append_text(counts, 640, part);
        }
        draw_nmea_stat_line(dc, x, y0 + 11 * line_height, line_width, counts, g_font_ui, kColorText);
    }

    RECT footer{area.left + margin, main_panel.bottom + gap,
                area.right - margin, area.bottom - margin};
    if (footer.bottom > footer.top + DP(20))
    {
        draw_panel(dc, footer.left, footer.top, footer.right - footer.left,
                   footer.bottom - footer.top);
        draw_nmea_stat_line(dc, footer.left + DP(12), footer.top + DP(7),
                            footer.right - footer.left - DP(24),
                            L"Monitor only - this NMEA path never sets the clock. UBX HID / TIM-TP remains the Mini's GPS timing source.",
                            g_font_bold, kColorText);
        draw_nmea_stat_line(dc, footer.left + DP(12), footer.top + DP(27),
                            footer.right - footer.left - DP(24),
                            L"The Mini exposes no PPS on this serial port. NMEA 0183 is not used for steering or for the NTP calibration.",
                            g_font_ui, kColorText);
        draw_nmea_stat_line(dc, footer.left + DP(12), footer.top + DP(47),
                            footer.right - footer.left - DP(24),
                            L"Checks: 82-character frames, XOR checksums, GNSS talker IDs (GP/GL/GA/GB/GI/GQ/GN), strict UTC/calendar, RMC status and mode, GGA fix quality.",
                            g_font_ui, kColorMuted);
        draw_nmea_stat_line(dc, footer.left + DP(12), footer.top + DP(65),
                            footer.right - footer.left - DP(24),
                            L"Only one talker feeds the fix. RMC supplies UTC date+time; GGA has no date and is shown only when its UTC second matches RMC.",
                            g_font_ui, kColorMuted);
    }
}

// Dispatches one paint of the NMEA window client area according to the tab.
void draw_nmea_window_page(HDC dc, int width, int height)
{
    RECT client{0, 0, width, height};
    FillRect(dc, &client, g_bg_brush);
    RECT chart = g_nmea_chart_rect;
    if (chart.right - chart.left < DP(160) || chart.bottom - chart.top < DP(160))
        chart = RECT{DP(12), DP(52), width - DP(12), height - DP(12)};
    switch (g_nmea_tab)
    {
    case NMEA_TAB_SKYPLOT:
        nmea_refresh_epoch_snapshot();
        draw_nmea_skyplot(dc, chart);
        break;
    case NMEA_TAB_CN0:
        nmea_refresh_epoch_snapshot();
        draw_nmea_cn0_plot(dc, chart);
        break;
    case NMEA_TAB_DOP:
        nmea_refresh_epoch_snapshot();
        draw_nmea_dop_plot(dc, chart);
        break;
    case NMEA_TAB_POSITION:
        nmea_refresh_epoch_snapshot();
        draw_nmea_position_plot(dc, chart);
        break;
    case NMEA_TAB_LATENCY:
        nmea_refresh_epoch_snapshot();
        draw_nmea_latency_plot(dc, chart);
        break;
    case NMEA_TAB_STATS:
    default:
        g_nmea_epoch_scratch.clear();
        draw_nmea_stats_page(dc, chart);
        break;
    }
}


// ---------------------------------------------------------------------------
// Window management: controls, layout, commands, painting and lifecycle.
// ---------------------------------------------------------------------------
void layout_nmea_window(HWND hwnd)
{
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    const int margin = DP(10);
    const int row_top = margin;
    const int row_height = DP(26);
    const int gap = DP(8);
    int x = margin;
    const int label_width = DP(64);
    if (g_nmea_port_label != nullptr)
        MoveWindow(g_nmea_port_label, x, row_top, label_width, row_height, TRUE);
    x += label_width + DP(4);
    const int combo_width = DP(240);
    if (g_nmea_port_combo != nullptr)
        MoveWindow(g_nmea_port_combo, x, row_top, combo_width, DP(320), TRUE);
    x += combo_width + gap;
    const int refresh_width = DP(84);
    if (g_nmea_refresh_button != nullptr)
        MoveWindow(g_nmea_refresh_button, x, row_top, refresh_width, row_height, TRUE);
    x += refresh_width + gap;
    const int connect_width = DP(110);
    if (g_nmea_connect_button != nullptr)
        MoveWindow(g_nmea_connect_button, x, row_top, connect_width, row_height, TRUE);
    x += connect_width + gap * 2;
    const int clear_width = DP(120);
    if (g_nmea_clear_button != nullptr)
        MoveWindow(g_nmea_clear_button, width - margin - clear_width,
                   row_top, clear_width, row_height, TRUE);
    const int status_width = (width - margin - clear_width - gap) - x;
    if (g_nmea_status_label != nullptr && status_width > DP(80))
        MoveWindow(g_nmea_status_label, x, row_top, status_width, row_height, TRUE);
    const int tab_top = row_top + row_height + gap;
    const int tab_height = DP(26);
    if (g_nmea_tab_control != nullptr)
        MoveWindow(g_nmea_tab_control, margin, tab_top,
                   width - 2 * margin, tab_height, TRUE);
    g_nmea_chart_rect.left = margin;
    g_nmea_chart_rect.top = tab_top + tab_height + DP(2);
    g_nmea_chart_rect.right = width - margin;
    g_nmea_chart_rect.bottom = height - margin;
}

void nmea_create_window_controls(HWND hwnd)
{
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    g_nmea_port_label = CreateWindowExW(0, L"STATIC", L"COM port:",
                                        WS_CHILD | WS_VISIBLE | SS_NOPREFIX | SS_CENTERIMAGE,
                                        0, 0, 10, 10, hwnd,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_PORT_LABEL)),
                                        instance, nullptr);
    g_nmea_port_combo = CreateWindowExW(0, L"COMBOBOX", L"",
                                        WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                            WS_VSCROLL | CBS_DROPDOWNLIST,
                                        0, 0, 10, 10, hwnd,
                                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_PORT_COMBO)),
                                        instance, nullptr);
    g_nmea_refresh_button = CreateWindowExW(0, L"BUTTON", L"Refresh",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                            0, 0, 10, 10, hwnd,
                                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_REFRESH_BUTTON)),
                                            instance, nullptr);
    g_nmea_connect_button = CreateWindowExW(0, L"BUTTON", L"Connect",
                                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                            0, 0, 10, 10, hwnd,
                                            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_CONNECT_BUTTON)),
                                            instance, nullptr);
    g_nmea_status_label = CreateWindowExW(0, L"STATIC", L"",
                                          WS_CHILD | WS_VISIBLE | SS_NOPREFIX |
                                              SS_CENTERIMAGE | SS_ENDELLIPSIS,
                                          0, 0, 10, 10, hwnd,
                                          reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_STATUS_LABEL)),
                                          instance, nullptr);
    g_nmea_clear_button = CreateWindowExW(0, L"BUTTON", L"Clear history",
                                          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                          0, 0, 10, 10, hwnd,
                                          reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_CLEAR_BUTTON)),
                                          instance, nullptr);
    g_nmea_tab_control = CreateWindowExW(0, WC_TABCONTROLW, L"",
                                         WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                         0, 0, 10, 10, hwnd,
                                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NMEA_TAB_CONTROL)),
                                         instance, nullptr);
    const HWND controls[] = { g_nmea_port_label, g_nmea_port_combo,
                              g_nmea_refresh_button, g_nmea_connect_button,
                              g_nmea_status_label, g_nmea_clear_button,
                              g_nmea_tab_control };
    for (HWND control : controls)
    {
        if (control != nullptr)
            SendMessageW(control, WM_SETFONT,
                         reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    }
    static const wchar_t* const tab_names[NMEA_TAB_COUNT] = {
        L"Stats", L"Skyplot", L"C/N0", L"DOP & sats", L"Position & CEP",
        L"Latency & speed"
    };
    TCITEMW item{};
    item.mask = TCIF_TEXT;
    for (int i = 0; i < NMEA_TAB_COUNT; ++i)
    {
        item.pszText = const_cast<wchar_t*>(tab_names[i]);
        TabCtrl_InsertItem(g_nmea_tab_control, i, &item);
    }
    TabCtrl_SetCurSel(g_nmea_tab_control, g_nmea_tab);
    nmea_populate_port_combo(g_nmea_saved_port);
    nmea_set_connection_ui(false,
        L"Choose a COM port and click Connect. NMEA monitoring is manual and never touches the clock.");
}

void nmea_handle_window_command(HWND hwnd, int code, int notify)
{
    // Tab changes arrive through WM_NOTIFY (see nmea_stats_window_proc); the
    // WM_COMMAND path only carries button clicks here.
    if (notify != BN_CLICKED)
        return;
    switch (code)
    {
    case IDC_NMEA_REFRESH_BUTTON:
        nmea_populate_port_combo(nmea_selected_port_name());
        return;
    case IDC_NMEA_CONNECT_BUTTON:
        if (g_nmea_ui_connected)
            nmea_disconnect_clicked();
        else
            nmea_connect_clicked();
        return;
    case IDC_NMEA_CLEAR_BUTTON:
        g_nmea_history.clear();
        g_nmea_epoch_scratch.clear();
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    default:
        break;
    }
}

void paint_nmea_stats(HWND hwnd)
{
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(hwnd, &paint);
    RECT client{};
    GetClientRect(hwnd, &client);
    const int width = std::max(1, static_cast<int>(client.right - client.left));
    const int height = std::max(1, static_cast<int>(client.bottom - client.top));
    HDC memory_dc = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, width, height);
    const HGDIOBJ old_bitmap = SelectObject(memory_dc, bitmap);
    draw_nmea_window_page(memory_dc, width, height);
    BitBlt(dc, 0, 0, width, height, memory_dc, 0, 0, SRCCOPY);
    SelectObject(memory_dc, old_bitmap);
    DeleteObject(bitmap);
    DeleteDC(memory_dc);
    EndPaint(hwnd, &paint);
}

LRESULT CALLBACK nmea_stats_window_proc(HWND hwnd, UINT message,
                                        WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
        nmea_create_window_controls(hwnd);
        SetTimer(hwnd, 1, 250, nullptr);
        layout_nmea_window(hwnd);
        return 0;
    case WM_SIZE:
        layout_nmea_window(hwnd);
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_TIMER:
        // The worker can exit on its own (open failure, unplug); mirror that
        // into the controls even if the disconnect message was lost.
        if (g_nmea_ui_connected && !g_nmea_monitor.is_active())
        {
            const wchar_t* reason = g_nmea_state.message[0] != L'\0'
                ? g_nmea_state.message
                : L"The NMEA reader stopped.";
            nmea_set_connection_ui(false, reason);
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_NOTIFY:
    {
        // SysTabControl32 reports tab selection changes through WM_NOTIFY
        // with an NMHDR block. The TCN_* codes live in the negative
        // notification space, so they never arrive through WM_COMMAND's
        // HIWORD(wParam) - handling them there would silently never fire.
        NMHDR* header = reinterpret_cast<NMHDR*>(lParam);
        if (header != nullptr &&
            reinterpret_cast<HWND>(header->hwndFrom) == g_nmea_tab_control &&
            static_cast<int>(header->code) == static_cast<int>(TCN_SELCHANGE))
        {
            const int selection = TabCtrl_GetCurSel(g_nmea_tab_control);
            g_nmea_tab = selection >= 0 && selection < NMEA_TAB_COUNT
                ? selection : NMEA_TAB_STATS;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_COMMAND:
        nmea_handle_window_command(hwnd, static_cast<int>(LOWORD(wParam)),
                                   static_cast<int>(HIWORD(wParam)));
        return 0;
    case WM_CTLCOLORSTATIC:
    {
        HDC control_dc = reinterpret_cast<HDC>(wParam);
        SetBkMode(control_dc, TRANSPARENT);
        SetTextColor(control_dc, kColorText);
        return static_cast<LRESULT>(reinterpret_cast<INT_PTR>(g_bg_brush));
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_nmea_stats(hwnd);
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        g_nmea_monitor.stop();
        g_nmea_ui_connected = false;
        g_nmea_port_label = nullptr;
        g_nmea_port_combo = nullptr;
        g_nmea_refresh_button = nullptr;
        g_nmea_connect_button = nullptr;
        g_nmea_status_label = nullptr;
        g_nmea_clear_button = nullptr;
        g_nmea_tab_control = nullptr;
        g_nmea_chart_rect = RECT{};
        if (g_nmea_details_hwnd == hwnd)
            g_nmea_details_hwnd = nullptr;
        g_nmea_state = NmeaState{};
        if (g_hwnd != nullptr)
        {
            MSG pending{};
            while (PeekMessageW(&pending, g_hwnd, WM_APP_NMEA, WM_APP_NMEA, PM_REMOVE))
            {
                if (pending.lParam != 0)
                    delete reinterpret_cast<NmeaUiMessage*>(pending.lParam);
            }
        }
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

void show_nmea_stats_window(HWND owner)
{
    if (g_nmea_details_hwnd != nullptr && IsWindow(g_nmea_details_hwnd))
    {
        ShowWindow(g_nmea_details_hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_nmea_details_hwnd);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = nmea_stats_window_proc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (window_class.hIcon == nullptr)
        window_class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    window_class.hIconSm = window_class.hIcon;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = L"NtpClientNmeaStats";
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;

    const DWORD style = WS_OVERLAPPEDWINDOW;
    RECT rect{0, 0, DP(1180), DP(800)};
    AdjustWindowRectEx(&rect, style, FALSE, 0);
    const int window_width = rect.right - rect.left;
    const int window_height = rect.bottom - rect.top;
    RECT owner_rect{};
    GetWindowRect(owner, &owner_rect);
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - window_width) / 2;
    int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - window_height) / 2;
    if (x < work_area.left) x = work_area.left;
    if (y < work_area.top) y = work_area.top;
    if (x + window_width > work_area.right) x = work_area.right - window_width;
    if (y + window_height > work_area.bottom) y = work_area.bottom - window_height;

    // No monitor is started here any more: the window opens in the manual
    // "not connected" state and the user picks a COM port and clicks Connect.
    g_nmea_details_hwnd = CreateWindowExW(0, L"NtpClientNmeaStats", L"NMEA 0183 Stats",
                                           style, x, y, window_width, window_height,
                                           owner, nullptr, instance, nullptr);
    if (g_nmea_details_hwnd != nullptr)
    {
        ShowWindow(g_nmea_details_hwnd, SW_SHOWNORMAL);
        UpdateWindow(g_nmea_details_hwnd);
    }
}

void handle_nmea_message(HWND, const NmeaUiMessage* message)
{
    if (message == nullptr)
        return;
    g_nmea_state = message->state;
    if ((message->events & NMEA_EVENT_CONNECTED) != 0)
    {
        wchar_t status[192] = {};
        std::swprintf(status, 192, L"Connected to %ls - waiting for NMEA sentences...",
                      g_nmea_state.port_name);
        nmea_set_connection_ui(true, status);
        return;
    }
    if ((message->events & NMEA_EVENT_DISCONNECTED) != 0 && g_nmea_ui_connected)
    {
        const wchar_t* reason = g_nmea_state.message[0] != L'\0'
            ? g_nmea_state.message
            : L"The NMEA reader stopped.";
        nmea_set_connection_ui(false, reason);
        return;
    }
    if (g_nmea_details_hwnd != nullptr)
        InvalidateRect(g_nmea_details_hwnd, nullptr, FALSE);
}

void nmea_monitor_callback(void*, const NmeaState& state, unsigned events)
{
    NmeaUiMessage* message = new NmeaUiMessage();
    message->state = state;
    message->events = events;
    if (!PostMessageW(g_hwnd, WM_APP_NMEA, 0, reinterpret_cast<LPARAM>(message)))
        delete message;
}
#endif

HWND create_settings_control(HWND parent, const wchar_t* cls, const wchar_t* text,
                                  DWORD style, DWORD ex_style, int id, int x, int y, int w, int h)
{
    HWND control = CreateWindowExW(ex_style, cls, text, WS_CHILD | WS_VISIBLE | style,
                                   x, y, w, h, parent,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   GetModuleHandleW(nullptr), nullptr);
    if (control != nullptr)
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    return control;
}

struct SettingsTooltipBinding
{
    HWND owner;
    HWND control;
    const wchar_t* text;
    bool combobox;
};

std::vector<SettingsTooltipBinding> g_settings_tooltips;
HWND g_settings_tooltip_window = nullptr;
HWND g_settings_tooltip_label = nullptr;
HWND g_settings_tooltip_owner = nullptr;
HWND g_settings_tooltip_anchor = nullptr;
HWND g_settings_tooltip_hover_owner = nullptr;
HWND g_settings_tooltip_hover_control = nullptr;
ULONGLONG g_settings_tooltip_hover_since = 0;
ULONGLONG g_settings_tooltip_shown_at = 0;
bool g_settings_tooltip_clicked = false;
bool g_settings_tooltip_dropped = false;
bool g_settings_tooltip_left_down = false;

const SettingsTooltipBinding* settings_tooltip_find(HWND owner, HWND control)
{
    for (const SettingsTooltipBinding& binding : g_settings_tooltips)
    {
        if (binding.owner == owner && binding.control == control)
            return &binding;
    }
    return nullptr;
}

bool settings_tooltip_is_combobox(HWND control)
{
    wchar_t class_name[32] = {};
    GetClassNameW(control, class_name, 32);
    return std::wcscmp(class_name, L"ComboBox") == 0;
}

// Pick exactly one active settings window: the foreground window, one of its
// child controls, or a combo-list popup belonging to one of our combos. Do not
// treat an arbitrary ancestor owner as active: the modeless GPS charts window is
// owned by the main window, which must not supply tooltips while the charts (or
// a dialog opened from them) are in front.
HWND settings_tooltip_active_owner(HWND foreground)
{
    if (foreground == nullptr)
        return nullptr;
    for (const SettingsTooltipBinding& binding : g_settings_tooltips)
    {
        if (binding.owner == nullptr || !IsWindowVisible(binding.owner) ||
            !IsWindowEnabled(binding.owner))
            continue;
        if (binding.owner == foreground || IsChild(binding.owner, foreground))
            return binding.owner;
    }
    // Combo dropdown lists are separate popup windows; resolve them back to the
    // dialog that owns the combo.
    for (const SettingsTooltipBinding& binding : g_settings_tooltips)
    {
        if (!binding.combobox || binding.owner == nullptr ||
            !IsWindowVisible(binding.owner) || !IsWindowEnabled(binding.owner))
            continue;
        COMBOBOXINFO info{};
        info.cbSize = sizeof(info);
        if (GetComboBoxInfo(binding.control, &info) && info.hwndList == foreground)
            return binding.owner;
    }
    return nullptr;
}

// A closed combo box's window rectangle includes its dropdown height. Use only
// the collapsed field plus a small border so it does not claim lower rows.
void settings_tooltip_control_hit_rect(HWND control, bool combobox, RECT& rect)
{
    if (!GetWindowRect(control, &rect))
    {
        SetRectEmpty(&rect);
        return;
    }
    if (!combobox)
        return;
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    if (GetComboBoxInfo(control, &info) && info.rcItem.bottom > info.rcItem.top)
    {
        const int border = std::max(static_cast<int>(info.rcItem.top), 3);
        const int closed_height = static_cast<int>(info.rcItem.bottom - info.rcItem.top) + 2 * border;
        if (closed_height > 0 && closed_height < static_cast<int>(rect.bottom - rect.top))
            rect.bottom = rect.top + closed_height;
    }
}

void settings_tooltip_measure(const wchar_t* text, int& width, int& height)
{
    const int max_width = DP(360);
    const int pad_x = DP(9);
    const int pad_y = DP(7);
    RECT measured{0, 0, max_width, 0};
    HDC dc = GetDC(nullptr);
    if (dc != nullptr)
    {
        HGDIOBJ previous = SelectObject(dc, g_font_ui);
        DrawTextW(dc, text, -1, &measured,
                  DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS);
        SelectObject(dc, previous);
        ReleaseDC(nullptr, dc);
    }
    width = std::min(max_width, static_cast<int>(measured.right)) + 2 * pad_x;
    height = static_cast<int>(measured.bottom) + 2 * pad_y;
    if (width < DP(160))
        width = DP(160);
    if (height < DP(32))
        height = DP(32);
}

LRESULT CALLBACK settings_tooltip_window_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CTLCOLORSTATIC:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);
        SetBkColor(dc, GetSysColor(COLOR_INFOBK));
        SetTextColor(dc, GetSysColor(COLOR_INFOTEXT));
        return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_INFOBK));
    }
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_NCDESTROY:
        if (g_settings_tooltip_window == hwnd)
        {
            g_settings_tooltip_window = nullptr;
            g_settings_tooltip_label = nullptr;
            g_settings_tooltip_owner = nullptr;
            g_settings_tooltip_anchor = nullptr;
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

bool settings_tooltip_ensure_window()
{
    if (g_settings_tooltip_window != nullptr && IsWindow(g_settings_tooltip_window))
        return true;
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_DROPSHADOW;
    window_class.lpfnWndProc = settings_tooltip_window_proc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = GetSysColorBrush(COLOR_INFOBK);
    window_class.lpszClassName = L"NtpClientSettingsTooltip";
    if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return false;
    HWND window = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
        window_class.lpszClassName, L"", WS_POPUP | WS_BORDER,
        0, 0, 1, 1, nullptr, nullptr, window_class.hInstance, nullptr);
    if (window == nullptr)
        return false;
    HWND label = CreateWindowExW(
        WS_EX_TRANSPARENT, L"STATIC", L"",
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
        0, 0, 1, 1, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(1)),
        window_class.hInstance, nullptr);
    if (label == nullptr)
    {
        DestroyWindow(window);
        return false;
    }
    SendMessageW(label, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_ui), TRUE);
    g_settings_tooltip_window = window;
    g_settings_tooltip_label = label;
    return true;
}

void settings_tooltip_hide()
{
    if (g_settings_tooltip_window != nullptr && IsWindow(g_settings_tooltip_window))
        ShowWindow(g_settings_tooltip_window, SW_HIDE);
    g_settings_tooltip_owner = nullptr;
    g_settings_tooltip_anchor = nullptr;
    g_settings_tooltip_hover_owner = nullptr;
    g_settings_tooltip_hover_control = nullptr;
    g_settings_tooltip_hover_since = 0;
    g_settings_tooltip_clicked = false;
    g_settings_tooltip_dropped = false;
}

void settings_tooltip_position(HWND anchor, bool combobox, int width, int height, bool above)
{
    RECT anchor_rect{};
    settings_tooltip_control_hit_rect(anchor, combobox, anchor_rect);
    POINT point{};
    GetCursorPos(&point);
    MONITORINFO monitor{};
    monitor.cbSize = sizeof(monitor);
    RECT work{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (GetMonitorInfoW(MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST), &monitor))
        work = monitor.rcWork;
    const int gap = DP(6);
    int x = anchor_rect.left;
    int y = above ? anchor_rect.top - gap - height : anchor_rect.bottom + gap;
    if (above)
    {
        if (y < work.top)
            y = anchor_rect.bottom + gap;
    }
    else if (y + height > work.bottom)
    {
        y = anchor_rect.top - gap - height;
    }
    if (y < work.top)
        y = work.top;
    if (y + height > work.bottom)
        y = work.bottom - height;
    if (y < work.top)
        y = work.top;
    if (x + width > work.right)
        x = work.right - width;
    if (x < work.left)
        x = work.left;
    SetWindowPos(g_settings_tooltip_window, HWND_TOPMOST, x, y, width, height,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void settings_tooltip_show(HWND owner, HWND anchor, bool clicked)
{
    const SettingsTooltipBinding* binding = settings_tooltip_find(owner, anchor);
    if (binding == nullptr || binding->text == nullptr || !settings_tooltip_ensure_window())
        return;
    int width = 0;
    int height = 0;
    settings_tooltip_measure(binding->text, width, height);
    const int pad_x = DP(9);
    const int pad_y = DP(7);
    SetWindowTextW(g_settings_tooltip_label, binding->text);
    // The popup title mirrors the help text for accessibility and test probes.
    SetWindowTextW(g_settings_tooltip_window, binding->text);
    MoveWindow(g_settings_tooltip_label, pad_x, pad_y,
               std::max(1, width - 2 * pad_x), std::max(1, height - 2 * pad_y), FALSE);
    const bool dropped = binding->combobox &&
        SendMessageW(anchor, CB_GETDROPPEDSTATE, 0, 0) != 0;
    settings_tooltip_position(anchor, binding->combobox, width, height, dropped);
    g_settings_tooltip_owner = owner;
    g_settings_tooltip_anchor = anchor;
    g_settings_tooltip_clicked = clicked;
    g_settings_tooltip_dropped = dropped;
    g_settings_tooltip_shown_at = GetTickCount64();
    g_settings_tooltip_hover_owner = nullptr;
    g_settings_tooltip_hover_control = nullptr;
    g_settings_tooltip_hover_since = 0;
}

void settings_tooltip_show_for_click(HWND owner, HWND clicked_control)
{
    const SettingsTooltipBinding* binding = settings_tooltip_find(owner, clicked_control);
    if (binding == nullptr)
    {
        for (const SettingsTooltipBinding& candidate : g_settings_tooltips)
        {
            if (candidate.owner == owner && candidate.combobox &&
                IsChild(candidate.control, clicked_control))
            {
                binding = &candidate;
                break;
            }
        }
    }
    if (binding != nullptr)
        settings_tooltip_show(owner, binding->control, true);
}

LRESULT CALLBACK settings_tooltip_control_proc(HWND hwnd, UINT message, WPARAM wParam,
                                                LPARAM lParam, UINT_PTR subclass_id,
                                                DWORD_PTR ref_data)
{
    const HWND owner = reinterpret_cast<HWND>(ref_data);
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK)
        settings_tooltip_show_for_click(owner, hwnd);
    else if (message == WM_KEYDOWN || message == WM_CHAR)
    {
        if (g_settings_tooltip_owner == owner)
            settings_tooltip_hide();
    }
    else if (message == WM_NCDESTROY)
        RemoveWindowSubclass(hwnd, settings_tooltip_control_proc, subclass_id);
    return DefSubclassProc(hwnd, message, wParam, lParam);
}

void add_settings_tooltip(HWND owner, HWND control, const wchar_t* text)
{
    if (owner == nullptr || control == nullptr || text == nullptr || text[0] == L'\0')
        return;
    for (const SettingsTooltipBinding& existing : g_settings_tooltips)
    {
        if (existing.owner == owner && existing.control == control)
            return;
    }
    SettingsTooltipBinding binding{};
    binding.owner = owner;
    binding.control = control;
    binding.text = text;
    binding.combobox = settings_tooltip_is_combobox(control);
    g_settings_tooltips.push_back(binding);
    wchar_t class_name[32] = {};
    GetClassNameW(control, class_name, 32);
    const bool interactive = std::wcscmp(class_name, L"Edit") == 0 ||
                             std::wcscmp(class_name, L"Button") == 0 ||
                             std::wcscmp(class_name, L"ComboBox") == 0;
    if (!interactive)
        return;
    SetWindowSubclass(control, settings_tooltip_control_proc, 1,
                      reinterpret_cast<DWORD_PTR>(owner));
    if (binding.combobox)
    {
        COMBOBOXINFO info{};
        info.cbSize = sizeof(info);
        if (GetComboBoxInfo(control, &info) && info.hwndItem != nullptr)
            SetWindowSubclass(info.hwndItem, settings_tooltip_control_proc, 1,
                              reinterpret_cast<DWORD_PTR>(owner));
    }
}

// Bind the same help text to an input and the nearest static label to its left.
#if NTP_LEO_ENABLED
void add_settings_tooltip_with_label(HWND owner, HWND control, const wchar_t* text)
{
    add_settings_tooltip(owner, control, text);
    if (owner == nullptr || control == nullptr)
        return;
    RECT control_rect{};
    settings_tooltip_control_hit_rect(control, settings_tooltip_is_combobox(control), control_rect);
    HWND best_label = nullptr;
    int best_gap = std::numeric_limits<int>::max();
    for (HWND child = GetWindow(owner, GW_CHILD); child != nullptr;
         child = GetWindow(child, GW_HWNDNEXT))
    {
        wchar_t class_name[32] = {};
        GetClassNameW(child, class_name, 32);
        if (std::wcscmp(class_name, L"Static") != 0)
            continue;
        RECT label_rect{};
        if (!GetWindowRect(child, &label_rect))
            continue;
        const int overlap_top = std::max(label_rect.top, control_rect.top);
        const int overlap_bottom = std::min(label_rect.bottom, control_rect.bottom);
        if (overlap_bottom <= overlap_top || label_rect.right > control_rect.left)
            continue;
        const int gap = control_rect.left - label_rect.right;
        if (gap < best_gap)
        {
            best_gap = gap;
            best_label = child;
        }
    }
    if (best_label != nullptr && best_gap <= DP(16))
        add_settings_tooltip(owner, best_label, text);
}
#endif

void remove_settings_tooltips(HWND owner)
{
    if (owner == nullptr)
        return;
    if (g_settings_tooltip_owner == owner || g_settings_tooltip_hover_owner == owner)
        settings_tooltip_hide();
    g_settings_tooltips.erase(
        std::remove_if(g_settings_tooltips.begin(), g_settings_tooltips.end(),
                       [owner](const SettingsTooltipBinding& binding)
                       { return binding.owner == owner; }),
        g_settings_tooltips.end());
    if (g_settings_tooltip_hover_owner == owner)
    {
        g_settings_tooltip_hover_owner = nullptr;
        g_settings_tooltip_hover_control = nullptr;
        g_settings_tooltip_hover_since = 0;
    }
}

void destroy_settings_tooltip_window()
{
    HWND window = g_settings_tooltip_window;
    g_settings_tooltip_window = nullptr;
    g_settings_tooltip_label = nullptr;
    g_settings_tooltip_owner = nullptr;
    g_settings_tooltip_anchor = nullptr;
    g_settings_tooltip_hover_owner = nullptr;
    g_settings_tooltip_hover_control = nullptr;
    if (window != nullptr && IsWindow(window))
        DestroyWindow(window);
}

void update_settings_tooltips()
{
    const HWND foreground = GetForegroundWindow();
    POINT point{};
    if (foreground == nullptr || !GetCursorPos(&point))
    {
        settings_tooltip_hide();
        return;
    }
    const bool left_down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    const bool left_click = left_down && !g_settings_tooltip_left_down;
    g_settings_tooltip_left_down = left_down;
    const HWND active_owner = settings_tooltip_active_owner(foreground);
    const SettingsTooltipBinding* hovered = nullptr;
    if (active_owner != nullptr)
    {
        // An open combo list is a separate popup that can cover controls in lower
        // rows of the same dialog, so check those lists before ordinary controls.
        for (const SettingsTooltipBinding& binding : g_settings_tooltips)
        {
            if (binding.owner != active_owner || !binding.combobox ||
                !IsWindowVisible(binding.control))
                continue;
            RECT dropped{};
            if (SendMessageW(binding.control, CB_GETDROPPEDSTATE, 0, 0) != 0 &&
                SendMessageW(binding.control, CB_GETDROPPEDCONTROLRECT, 0,
                             reinterpret_cast<LPARAM>(&dropped)) != 0 &&
                PtInRect(&dropped, point))
            {
                hovered = &binding;
                break;
            }
        }
        if (hovered == nullptr)
        {
            for (const SettingsTooltipBinding& binding : g_settings_tooltips)
            {
                if (binding.owner != active_owner || !IsWindowVisible(binding.control))
                    continue;
                RECT hit{};
                settings_tooltip_control_hit_rect(binding.control, binding.combobox, hit);
                if (PtInRect(&hit, point))
                {
                    hovered = &binding;
                    break;
                }
            }
        }
    }
    const ULONGLONG now = GetTickCount64();
    if (g_settings_tooltip_window == nullptr || !IsWindowVisible(g_settings_tooltip_window))
    {
        if (hovered == nullptr)
        {
            g_settings_tooltip_hover_owner = nullptr;
            g_settings_tooltip_hover_control = nullptr;
            g_settings_tooltip_hover_since = 0;
            return;
        }
        if (left_click)
        {
            settings_tooltip_show(hovered->owner, hovered->control, true);
            return;
        }
        if (g_settings_tooltip_hover_owner != hovered->owner ||
            g_settings_tooltip_hover_control != hovered->control)
        {
            g_settings_tooltip_hover_owner = hovered->owner;
            g_settings_tooltip_hover_control = hovered->control;
            g_settings_tooltip_hover_since = now;
            return;
        }
        if (now - g_settings_tooltip_hover_since >= 550)
            settings_tooltip_show(hovered->owner, hovered->control, false);
        return;
    }

    const SettingsTooltipBinding* current =
        settings_tooltip_find(g_settings_tooltip_owner, g_settings_tooltip_anchor);
    if (current == nullptr ||
        g_settings_tooltip_owner != active_owner ||
        !IsWindowVisible(g_settings_tooltip_anchor))
    {
        settings_tooltip_hide();
        return;
    }

    RECT anchor_rect{};
    settings_tooltip_control_hit_rect(current->control, current->combobox, anchor_rect);
    bool engaged = PtInRect(&anchor_rect, point);
    RECT dropped{};
    const bool dropped_open = current->combobox &&
        SendMessageW(current->control, CB_GETDROPPEDSTATE, 0, 0) != 0 &&
        SendMessageW(current->control, CB_GETDROPPEDCONTROLRECT, 0,
                     reinterpret_cast<LPARAM>(&dropped)) != 0;
    if (dropped_open && PtInRect(&dropped, point))
        engaged = true;
    const bool other = hovered != nullptr && hovered->control != g_settings_tooltip_anchor &&
                       hovered->owner == g_settings_tooltip_owner;

    if (!engaged)
    {
        const bool grace_expired = !g_settings_tooltip_clicked ||
            now - g_settings_tooltip_shown_at > 800;
        if (left_click || other || grace_expired)
        {
            settings_tooltip_hide();
            if (other && hovered != nullptr)
            {
                g_settings_tooltip_hover_owner = hovered->owner;
                g_settings_tooltip_hover_control = hovered->control;
                g_settings_tooltip_hover_since = now;
            }
        }
        return;
    }

    if (dropped_open != g_settings_tooltip_dropped)
    {
        g_settings_tooltip_dropped = dropped_open;
        RECT tooltip_rect{};
        GetWindowRect(g_settings_tooltip_window, &tooltip_rect);
        settings_tooltip_position(current->control, current->combobox,
                                  tooltip_rect.right - tooltip_rect.left,
                                  tooltip_rect.bottom - tooltip_rect.top,
                                  dropped_open);
    }
}


bool read_dialog_double(HWND dlg, int id, double& value)
{
    wchar_t text[64] = {};
    GetDlgItemTextW(dlg, id, text, 64);
    wchar_t* end = nullptr;
    errno = 0;
    const double parsed = std::wcstod(text, &end);
    if (errno != 0 || end == text || *end != L'\0' || !std::isfinite(parsed))
        return false;
    value = parsed;
    return true;
}

// Reads an edit field that may be left blank: blank means "not set" and still
// parses as success so the caller can fall back to automatic behaviour. Any
// non-blank garbage fails, like read_dialog_double.
bool read_dialog_optional_double(HWND dlg, int id, bool& present, double& value)
{
    wchar_t text[64] = {};
    GetDlgItemTextW(dlg, id, text, 64);
    const wchar_t* start = text;
    while (*start == L' ' || *start == L'\t')
        ++start;
    if (*start == L'\0')
    {
        present = false;
        return true;
    }
    wchar_t* end = nullptr;
    errno = 0;
    const double parsed = std::wcstod(start, &end);
    if (errno != 0 || end == start || *end != L'\0' || !std::isfinite(parsed))
        return false;
    present = true;
    value = parsed;
    return true;
}

bool read_dialog_int(HWND dlg, int id, int& value)
{
    wchar_t text[64] = {};
    GetDlgItemTextW(dlg, id, text, 64);
    wchar_t* end = nullptr;
    errno = 0;
    const long parsed = std::wcstol(text, &end, 10);
    if (errno != 0 || end == text || *end != L'\0' || parsed < -100000 || parsed > 100000)
        return false;
    value = static_cast<int>(parsed);
    return true;
}

#if NTP_LEO_ENABLED
// Enable or disable the GPSDO-specific rows of the sync settings dialog.
// Without a connected Leo Bodnar Mini those rows stay visible but disabled.
void refresh_sync_settings_leo_state(HWND dlg)
{
    const BOOL connected = g_gpsdo_connected ? TRUE : FALSE;
    const bool rate_steer = SendDlgItemMessageW(dlg, IDC_SET_RATE_STEER_CHECK, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool auto_cal = SendDlgItemMessageW(dlg, IDC_SET_AUTO_CAL_CHECK, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const BOOL rate_fields = connected && rate_steer;
    const BOOL latency_field = connected && !auto_cal;
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_DEADBAND_LABEL), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_DEADBAND_EDIT), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_FILTER_WINDOW_LABEL), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_FILTER_WINDOW_EDIT), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_STEP_LABEL), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_STEP_EDIT), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_PULSE_FRESH_LABEL), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_PULSE_FRESH_EDIT), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_CAL_WINDOW_LABEL), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_CAL_WINDOW_EDIT), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_CAL_MIN_LABEL), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_GPSDO_CAL_MIN_EDIT), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_RATE_STEER_CHECK), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_RATE_TAU_LABEL), rate_fields);
    EnableWindow(GetDlgItem(dlg, IDC_SET_RATE_TAU_EDIT), rate_fields);
    EnableWindow(GetDlgItem(dlg, IDC_SET_RATE_MAX_PPM_LABEL), rate_fields);
    EnableWindow(GetDlgItem(dlg, IDC_SET_RATE_MAX_PPM_EDIT), rate_fields);
    EnableWindow(GetDlgItem(dlg, IDC_SET_AUTO_CAL_CHECK), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_LATENCY_LABEL), latency_field);
    EnableWindow(GetDlgItem(dlg, IDC_SET_LATENCY_EDIT), latency_field);
    EnableWindow(GetDlgItem(dlg, IDC_SET_CHART_WINDOW_LABEL), connected);
    EnableWindow(GetDlgItem(dlg, IDC_SET_CHART_WINDOW_EDIT), connected);
    SetDlgItemTextW(dlg, IDC_SET_LEO_NOTE, connected
        ? L""
        : L"Leo Bodnar Mini GPS not connected - GPSDO settings are disabled.");
}
#endif

void apply_sync_settings_dialog(HWND dlg)
{
    double target = 0.0, ntp_deadband = 0.0;
    int median = 3;
#if NTP_LEO_ENABLED
    double deadband = 0.0, manual = 0.0;
    double rate_tau = 90.0, rate_max_ppm = 100.0;
    double step_threshold = 25.0, pulse_fresh = 2000.0;
    int window = 15, chart_window_seconds = chart_window::kDefaultSeconds;
    int calibration_window = 15, calibration_min = 5;
    double comp_min = 0.0, comp_max = 0.0;
    bool comp_min_present = false, comp_max_present = false;
    const bool okay = read_dialog_double(dlg, IDC_SET_TARGET_EDIT, target) &&
        read_dialog_double(dlg, IDC_SET_GPSDO_DEADBAND_EDIT, deadband) &&
        read_dialog_double(dlg, IDC_SET_GPSDO_STEP_EDIT, step_threshold) &&
        read_dialog_double(dlg, IDC_SET_GPSDO_PULSE_FRESH_EDIT, pulse_fresh) &&
        read_dialog_double(dlg, IDC_SET_NTP_DEADBAND_EDIT, ntp_deadband) &&
        read_dialog_double(dlg, IDC_SET_LATENCY_EDIT, manual) &&
        read_dialog_double(dlg, IDC_SET_RATE_TAU_EDIT, rate_tau) &&
        read_dialog_double(dlg, IDC_SET_RATE_MAX_PPM_EDIT, rate_max_ppm) &&
        read_dialog_int(dlg, IDC_SET_FILTER_WINDOW_EDIT, window) &&
        read_dialog_int(dlg, IDC_SET_GPSDO_CAL_WINDOW_EDIT, calibration_window) &&
        read_dialog_int(dlg, IDC_SET_GPSDO_CAL_MIN_EDIT, calibration_min) &&
        read_dialog_int(dlg, IDC_SET_NTP_MEDIAN_EDIT, median) &&
        read_dialog_int(dlg, IDC_SET_CHART_WINDOW_EDIT, chart_window_seconds) &&
        read_dialog_optional_double(dlg, IDC_SET_COMP_MIN_EDIT, comp_min_present, comp_min) &&
        read_dialog_optional_double(dlg, IDC_SET_COMP_MAX_EDIT, comp_max_present, comp_max) &&
        comp_min_present == comp_max_present &&
        (!comp_min_present ||
         (comp_min >= -1000.0 && comp_min <= 1000.0 &&
          comp_max >= -1000.0 && comp_max <= 1000.0 &&
          comp_max - comp_min >= 0.001)) &&
        target >= -1000.0 && target <= 1000.0 &&
        deadband >= 0.0 && deadband <= 100.0 &&
        step_threshold >= 1.0 && step_threshold <= 1000.0 &&
        pulse_fresh >= 100.0 && pulse_fresh <= 60000.0 &&
        ntp_deadband >= 0.0 && ntp_deadband <= 100.0 &&
        manual >= 0.0 && manual <= 50.0 &&
        rate_tau >= 10.0 && rate_tau <= 600.0 &&
        rate_max_ppm >= 1.0 && rate_max_ppm <= 1000.0 &&
        window >= 3 && window <= kPulseFilterWindow && median >= 1 && median <= 15 &&
        calibration_window >= 3 && calibration_window <= kPulseFilterWindow &&
        calibration_min >= 2 && calibration_min <= calibration_window &&
        chart_window_seconds >= chart_window::kMinSeconds &&
        chart_window_seconds <= chart_window::kMaxSeconds;
#else
    const bool okay = read_dialog_double(dlg, IDC_SET_TARGET_EDIT, target) &&
        read_dialog_double(dlg, IDC_SET_NTP_DEADBAND_EDIT, ntp_deadband) &&
        read_dialog_int(dlg, IDC_SET_NTP_MEDIAN_EDIT, median) &&
        target >= -1000.0 && target <= 1000.0 &&
        ntp_deadband >= 0.0 && ntp_deadband <= 100.0 &&
        median >= 1 && median <= 15;
#endif
    if (!okay)
    {
#if NTP_LEO_ENABLED
        MessageBoxW(dlg,
                    L"Check the sync settings: target is -1000..1000 ms, deadbands are 0..100 ms, "
                    L"pulse window is 3..64 pulses, NTP median is 1..15 samples, latency is 0..50 ms, "
                    L"rate time constant is 10..600 s, max slew is 1..1000 ppm and chart window "
                    L"is 10..3600 s, step threshold is 1..1000 ms, pulse freshness is "
                    L"100..60000 ms, latency calibration window/minimum is 3..64 with min "
                    L"2..window, and the comparison Y limits must be blank on both fields or a "
                    L"low-below-high pair within -1000..1000 ms.",
                    L"GPSDO sync settings", MB_OK | MB_ICONWARNING);
#else
        MessageBoxW(dlg,
                    L"Check the sync settings: target is -1000..1000 ms, NTP sync deadband is "
                    L"0..100 ms and NTP median is 1..15 samples.",
                    L"NTP sync settings", MB_OK | MB_ICONWARNING);
#endif
        return;
    }
#if NTP_LEO_ENABLED
    const bool new_auto = SendMessageW(GetDlgItem(dlg, IDC_SET_AUTO_CAL_CHECK), BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool new_rate = SendMessageW(GetDlgItem(dlg, IDC_SET_RATE_STEER_CHECK), BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool old_auto = g_pulse_auto_calibrate.load();
    const bool old_rate = g_gpsdo_rate_steering.load();
    const double old_tau = g_rate_time_constant_s.load();
    const double old_max_ppm = g_rate_max_adjustment_ppm.load();
    const int old_window = g_gpsdo_filter_window.load();
    const int old_calibration_window = g_gpsdo_calibration_window.load();
    const int old_calibration_min = g_gpsdo_calibration_min_samples.load();
#endif
    g_sync_target_offset_ms.store(target);
#if NTP_LEO_ENABLED
    g_gpsdo_steering_deadband_ms.store(deadband);
    g_gpsdo_step_threshold_ms.store(step_threshold);
    g_gpsdo_pulse_fresh_ms.store(pulse_fresh);
#endif
    g_ntp_sync_deadband_ms.store(ntp_deadband);
    g_ntp_sync_median_samples.store(median);
#if NTP_LEO_ENABLED
    g_gpsdo_filter_window.store(window);
    g_gpsdo_calibration_window.store(calibration_window);
    g_gpsdo_calibration_min_samples.store(calibration_min);
    g_pulse_manual_latency_ms.store(manual);
    g_pulse_auto_calibrate.store(new_auto);
    g_gpsdo_rate_steering.store(new_rate);
    g_rate_time_constant_s.store(rate_tau);
    g_rate_max_adjustment_ppm.store(rate_max_ppm);
    g_chart_window_seconds.store(chart_window_seconds);
    g_comparison_static_set = comp_min_present;
    if (comp_min_present)
    {
        g_comparison_static_low = comp_min;
        g_comparison_static_high = comp_max;
    }
    if (!new_auto)
    {
        g_gpsdo_pulse_latency_ms.store(manual);
        g_gpsdo_pulse_latency_valid.store(true);
    }
    else if (!old_auto)
    {
        load_gpsdo_pulse_calibration();
    }
    if (window != old_window)
        reset_gpsdo_pulse_filter();
    if (calibration_window != old_calibration_window || calibration_min != old_calibration_min)
    {
        g_calibration_count = 0;
        g_calibration_next = 0;
        load_gpsdo_pulse_calibration();
    }
    if (new_rate != old_rate || rate_tau != old_tau || rate_max_ppm != old_max_ppm)
    {
        clock_rate_restore_and_reset();
        if (g_gpsdo_clock_sync.load())
        {
            g_gpsdo_sync_attempted = false;
            g_gpsdo_sync_ok = false;
            g_gpsdo_sync_error = 0;
        }
    }
    apply_pulse_latency_to_history();
#endif
    save_sync_settings();
#if NTP_LEO_ENABLED
    update_gpsdo_text();
    if (!g_ntp_enabled_for_run)
    {
        update_gpsdo_only_metrics();
        update_gpsdo_only_status();
    }
    if (g_gps_details_hwnd != nullptr)
        InvalidateRect(g_gps_details_hwnd, nullptr, TRUE);
#endif
    if (g_hwnd != nullptr)
        InvalidateRect(g_hwnd, nullptr, FALSE);
    DestroyWindow(dlg);
}

LRESULT CALLBACK sync_settings_window_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        RECT client{};
        GetClientRect(hwnd, &client);
        const int label_x = DP(18);
        const int edit_x = client.right - DP(106);
        const int edit_w = DP(84);
        const int row_h = DP(27);
        const int first_y = DP(14);
#if NTP_LEO_ENABLED
        const wchar_t* labels[] = {
            L"Target offset (NTP - PC), ms:",
            L"GPSDO steering deadband, ms:",
            L"GPSDO pulse filter window, samples:",
            L"NTP sync deadband, ms:",
            L"NTP median samples:",
            L"GPSDO rate step threshold, ms:",
            L"GPSDO pulse freshness, ms:",
            L"GPSDO latency calibration window:",
            L"GPSDO latency calibration min samples:"
        };
        const int ids[] = {
            IDC_SET_TARGET_EDIT, IDC_SET_GPSDO_DEADBAND_EDIT, IDC_SET_FILTER_WINDOW_EDIT,
            IDC_SET_NTP_DEADBAND_EDIT, IDC_SET_NTP_MEDIAN_EDIT, IDC_SET_GPSDO_STEP_EDIT,
            IDC_SET_GPSDO_PULSE_FRESH_EDIT, IDC_SET_GPSDO_CAL_WINDOW_EDIT,
            IDC_SET_GPSDO_CAL_MIN_EDIT
        };
        const int label_ids[] = {
            0, IDC_SET_GPSDO_DEADBAND_LABEL, IDC_SET_FILTER_WINDOW_LABEL, 0, 0,
            IDC_SET_GPSDO_STEP_LABEL, IDC_SET_GPSDO_PULSE_FRESH_LABEL,
            IDC_SET_GPSDO_CAL_WINDOW_LABEL, IDC_SET_GPSDO_CAL_MIN_LABEL
        };
        const wchar_t* row_help[] = {
            L"Clock offset to hold in milliseconds (default 0). Positive means the PC clock is behind the reference. Applies to NTP and GPSDO corrections.",
            L"GPSDO phase error below which no new clock nudge is made, in milliseconds (default 0.5). Smooth rate steering keeps running inside this deadband.",
            L"Recent TIM-TP pulse offsets combined into the GPSDO median (default 15, range 3..64). A larger window smooths the trace and rejects more late USB replies, but responds more slowly.",
            L"Smallest NTP correction applied, in milliseconds (default 0.25). Smaller corrections are skipped; a larger deadband gives a quieter clock but tolerates more offset.",
            L"Clean, delay-screened NTP replies combined into the sync median (default 3, range 1..15). More samples reject outliers better but react more slowly to a real step.",
            L"Phase error at or above this size, in milliseconds (default 25), requests one direct SetSystemTime step instead of smooth rate steering.",
            L"TIM-TP pulses older than this, in milliseconds (default 2000), are ignored by charts, steering, and latency learning. Lower values reject stale replies sooner.",
            L"Auto-learned pulse-latency samples kept in the median (default 15, range 3..64). A larger window gives steadier latency but adapts more slowly.",
            L"Latency measurements required before an auto-learned pulse latency is applied (default 5, range 2..window).",
        };
        const int row_count = 9;
#else
        const wchar_t* labels[] = {
            L"Target offset (NTP - PC), ms:",
            L"NTP sync deadband, ms:",
            L"NTP median samples:"
        };
        const int ids[] = {
            IDC_SET_TARGET_EDIT, IDC_SET_NTP_DEADBAND_EDIT, IDC_SET_NTP_MEDIAN_EDIT
        };
        const int label_ids[] = {0, 0, 0};
        const wchar_t* row_help[] = {
            L"Clock offset to hold in milliseconds (default 0). Positive means the PC clock is behind the reference. Applies to NTP and GPSDO corrections.",
            L"Smallest NTP correction applied, in milliseconds (default 0.25). Smaller corrections are skipped; a larger deadband gives a quieter clock but tolerates more offset.",
            L"Clean, delay-screened NTP replies combined into the sync median (default 3, range 1..15). More samples reject outliers better but react more slowly to a real step.",
        };
        const int row_count = 3;
#endif
        for (int i = 0; i < row_count; ++i)
        {
            const int y = first_y + i * row_h;
            HWND label_control = create_settings_control(hwnd, L"STATIC", labels[i], SS_NOPREFIX, 0,
                                    label_ids[i], label_x, y + DP(4),
                                    edit_x - label_x - DP(8), DP(18));
            HWND edit_control = create_settings_control(hwnd, L"EDIT", L"",
                                    WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                    ids[i], edit_x, y, edit_w, DP(23));
            add_settings_tooltip(hwnd, label_control, row_help[i]);
            add_settings_tooltip(hwnd, edit_control, row_help[i]);
        }
        wchar_t text[64] = {};
        auto set_edit_double = [&](int id, double value)
        {
            std::swprintf(text, 64, L"%.3f", value);
            HWND edit = GetDlgItem(hwnd, id);
            if (edit != nullptr)
                SetWindowTextW(edit, text);
        };
        auto set_edit_int = [&](int id, int value)
        {
            std::swprintf(text, 64, L"%d", value);
            HWND edit = GetDlgItem(hwnd, id);
            if (edit != nullptr)
                SetWindowTextW(edit, text);
        };
        set_edit_double(IDC_SET_TARGET_EDIT, g_sync_target_offset_ms.load());
        set_edit_double(IDC_SET_NTP_DEADBAND_EDIT, g_ntp_sync_deadband_ms.load());
        set_edit_int(IDC_SET_NTP_MEDIAN_EDIT, g_ntp_sync_median_samples.load());
#if NTP_LEO_ENABLED
        set_edit_double(IDC_SET_GPSDO_DEADBAND_EDIT, g_gpsdo_steering_deadband_ms.load());
        set_edit_double(IDC_SET_GPSDO_STEP_EDIT, g_gpsdo_step_threshold_ms.load());
        set_edit_double(IDC_SET_GPSDO_PULSE_FRESH_EDIT, g_gpsdo_pulse_fresh_ms.load());
        set_edit_int(IDC_SET_GPSDO_CAL_WINDOW_EDIT, g_gpsdo_calibration_window.load());
        set_edit_int(IDC_SET_GPSDO_CAL_MIN_EDIT, g_gpsdo_calibration_min_samples.load());
        const bool auto_cal = g_pulse_auto_calibrate.load();
        const bool rate_steer = g_gpsdo_rate_steering.load();
        set_edit_int(IDC_SET_FILTER_WINDOW_EDIT, g_gpsdo_filter_window.load());
        const double latency = g_gpsdo_pulse_latency_valid.load()
            ? g_gpsdo_pulse_latency_ms.load() : g_pulse_manual_latency_ms.load();
        HWND rate_check = create_settings_control(hwnd, L"BUTTON", L"Smooth rate steering (recommended for GPSDO)",
                                WS_TABSTOP | BS_AUTOCHECKBOX, 0, IDC_SET_RATE_STEER_CHECK,
                                label_x, DP(260), client.right - 2 * label_x, DP(22));
        SendDlgItemMessageW(hwnd, IDC_SET_RATE_STEER_CHECK, BM_SETCHECK,
                            rate_steer ? BST_CHECKED : BST_UNCHECKED, 0);
        add_settings_tooltip(hwnd, rate_check,
            L"Use the PI controller to trim the clock rate smoothly (default on). Turn off to use direct SetSystemTime phase steps for GPSDO corrections.");
        const wchar_t* rate_tau_help =
            L"Time constant for smooth phase correction, in seconds (default 90, range 10..600). Larger values correct more gently but take longer to converge.";
        const wchar_t* rate_max_help =
            L"Maximum smooth rate adjustment, in ppm (default 100, range 1..1000). Bounds both the learned frequency error and the proportional trim.";
        HWND rate_tau_label = create_settings_control(hwnd, L"STATIC", L"Rate steering time constant, s:",
                                SS_NOPREFIX, 0, IDC_SET_RATE_TAU_LABEL, label_x, DP(293),
                                edit_x - label_x - DP(8), DP(18));
        HWND rate_tau_edit = create_settings_control(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                IDC_SET_RATE_TAU_EDIT, edit_x, DP(289), edit_w, DP(23));
        add_settings_tooltip(hwnd, rate_tau_label, rate_tau_help);
        add_settings_tooltip(hwnd, rate_tau_edit, rate_tau_help);
        HWND rate_max_label = create_settings_control(hwnd, L"STATIC", L"Maximum rate adjustment, ppm:",
                                SS_NOPREFIX, 0, IDC_SET_RATE_MAX_PPM_LABEL, label_x, DP(320),
                                edit_x - label_x - DP(8), DP(18));
        HWND rate_max_edit = create_settings_control(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                IDC_SET_RATE_MAX_PPM_EDIT, edit_x, DP(316), edit_w, DP(23));
        add_settings_tooltip(hwnd, rate_max_label, rate_max_help);
        add_settings_tooltip(hwnd, rate_max_edit, rate_max_help);
        set_edit_double(IDC_SET_RATE_TAU_EDIT, g_rate_time_constant_s.load());
        set_edit_double(IDC_SET_RATE_MAX_PPM_EDIT, g_rate_max_adjustment_ppm.load());
        HWND auto_cal_check = create_settings_control(hwnd, L"BUTTON", L"Auto-learn pulse latency from NTP",
                                WS_TABSTOP | BS_AUTOCHECKBOX, 0, IDC_SET_AUTO_CAL_CHECK,
                                label_x, DP(346), client.right - 2 * label_x, DP(22));
        SendDlgItemMessageW(hwnd, IDC_SET_AUTO_CAL_CHECK, BM_SETCHECK,
                            auto_cal ? BST_CHECKED : BST_UNCHECKED, 0);
        add_settings_tooltip(hwnd, auto_cal_check,
            L"Learn GPSDO USB pulse latency from NTP comparisons (default on). Turn off to use the manual latency and stop NTP latency learning.");
        const wchar_t* latency_help =
            L"Fixed pulse latency used when auto-learn is off, in milliseconds (range 0..50).";
        HWND latency_label = create_settings_control(hwnd, L"STATIC", L"Manual pulse latency, ms (used when auto is off):",
                                SS_NOPREFIX, 0, IDC_SET_LATENCY_LABEL, label_x, DP(377),
                                edit_x - label_x - DP(8), DP(18));
        HWND latency_edit = create_settings_control(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                IDC_SET_LATENCY_EDIT, edit_x, DP(373), edit_w, DP(23));
        add_settings_tooltip(hwnd, latency_label, latency_help);
        add_settings_tooltip(hwnd, latency_edit, latency_help);
        set_edit_double(IDC_SET_LATENCY_EDIT, latency);
        const wchar_t* chart_help =
            L"Time span shown by the GPSDO history charts, in seconds (default 600, range 10..3600). Applies immediately.";
        HWND chart_label = create_settings_control(hwnd, L"STATIC", L"GPS chart window, seconds:",
                                SS_NOPREFIX, 0, IDC_SET_CHART_WINDOW_LABEL, label_x, DP(404),
                                edit_x - label_x - DP(8), DP(18));
        HWND chart_edit = create_settings_control(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                IDC_SET_CHART_WINDOW_EDIT, edit_x, DP(400), edit_w, DP(23));
        add_settings_tooltip(hwnd, chart_label, chart_help);
        add_settings_tooltip(hwnd, chart_edit, chart_help);
        set_edit_int(IDC_SET_CHART_WINDOW_EDIT, g_chart_window_seconds.load());
        const wchar_t* comp_help =
            L"Fixed Y-axis limits for the NTP vs GPSDO chart, in milliseconds. Leave both fields "
            L"blank for automatic scaling (or a pinned scale from the chart's pin Y button). "
            L"A valid pair snaps to nice ticks and always includes zero; the range must be low "
            L"below high within -1000..1000 ms.";
        HWND comp_min_label = create_settings_control(hwnd, L"STATIC", L"Comparison chart Y min, ms (blank = auto):",
                                SS_NOPREFIX, 0, IDC_SET_COMP_MIN_LABEL, label_x, DP(431),
                                edit_x - label_x - DP(8), DP(18));
        HWND comp_min_edit = create_settings_control(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                IDC_SET_COMP_MIN_EDIT, edit_x, DP(427), edit_w, DP(23));
        add_settings_tooltip(hwnd, comp_min_label, comp_help);
        add_settings_tooltip(hwnd, comp_min_edit, comp_help);
        HWND comp_max_label = create_settings_control(hwnd, L"STATIC", L"Comparison chart Y max, ms (blank = auto):",
                                SS_NOPREFIX, 0, IDC_SET_COMP_MAX_LABEL, label_x, DP(458),
                                edit_x - label_x - DP(8), DP(18));
        HWND comp_max_edit = create_settings_control(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                                IDC_SET_COMP_MAX_EDIT, edit_x, DP(454), edit_w, DP(23));
        add_settings_tooltip(hwnd, comp_max_label, comp_help);
        add_settings_tooltip(hwnd, comp_max_edit, comp_help);
        if (g_comparison_static_set)
        {
            set_edit_double(IDC_SET_COMP_MIN_EDIT, g_comparison_static_low);
            set_edit_double(IDC_SET_COMP_MAX_EDIT, g_comparison_static_high);
        }
        create_settings_control(hwnd, L"STATIC", L"", SS_NOPREFIX, 0, IDC_SET_LEO_NOTE,
                                label_x, DP(485), client.right - 2 * label_x, DP(20));
        SetTimer(hwnd, 1, 500, nullptr);
        refresh_sync_settings_leo_state(hwnd);
#endif
        create_settings_control(hwnd, L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON,
                                0, IDC_SET_OK_BUTTON, client.right - DP(196), client.bottom - DP(38),
                                DP(84), DP(27));
        create_settings_control(hwnd, L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON,
                                0, IDC_SET_CANCEL_BUTTON, client.right - DP(104), client.bottom - DP(38),
                                DP(84), DP(27));
        return 0;
    }
    case WM_COMMAND:
#if NTP_LEO_ENABLED
        if (LOWORD(wParam) == IDC_SET_RATE_STEER_CHECK && HIWORD(wParam) == BN_CLICKED)
        {
            refresh_sync_settings_leo_state(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDC_SET_AUTO_CAL_CHECK && HIWORD(wParam) == BN_CLICKED)
        {
            refresh_sync_settings_leo_state(hwnd);
            return 0;
        }
#endif
        if (LOWORD(wParam) == IDC_SET_OK_BUTTON || LOWORD(wParam) == IDOK)
        {
            apply_sync_settings_dialog(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDC_SET_CANCEL_BUTTON || LOWORD(wParam) == IDCANCEL)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
#if NTP_LEO_ENABLED
    case WM_TIMER:
        refresh_sync_settings_leo_state(hwnd);
        return 0;
#endif
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
#if NTP_LEO_ENABLED
        KillTimer(hwnd, 1);
#endif
        remove_settings_tooltips(hwnd);
        if (g_sync_settings_hwnd == hwnd)
            g_sync_settings_hwnd = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

void show_sync_settings_dialog(HWND owner)
{
    if (g_sync_settings_hwnd != nullptr && IsWindow(g_sync_settings_hwnd))
    {
        ShowWindow(g_sync_settings_hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_sync_settings_hwnd);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = sync_settings_window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszClassName = L"NtpClientSyncSettings";
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
#if NTP_LEO_ENABLED
    RECT rect{0, 0, DP(560), DP(554)};
#else
    RECT rect{0, 0, DP(560), DP(150)};
#endif
    AdjustWindowRectEx(&rect, style, FALSE, WS_EX_DLGMODALFRAME);
    const int window_width = rect.right - rect.left;
    const int window_height = rect.bottom - rect.top;
    RECT owner_rect{};
    GetWindowRect(owner, &owner_rect);
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - window_width) / 2;
    int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - window_height) / 2;
    if (x < work_area.left) x = work_area.left;
    if (y < work_area.top) y = work_area.top;
    if (x + window_width > work_area.right) x = work_area.right - window_width;
    if (y + window_height > work_area.bottom) y = work_area.bottom - window_height;
    g_sync_settings_hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"NtpClientSyncSettings",
#if NTP_LEO_ENABLED
                                           L"GPSDO & NTP sync settings", style, x, y,
#else
                                           L"NTP sync settings", style, x, y,
#endif
                                           window_width, window_height, owner, nullptr, instance, nullptr);
    if (g_sync_settings_hwnd == nullptr)
        return;
    EnableWindow(owner, FALSE);
    ShowWindow(g_sync_settings_hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_sync_settings_hwnd);
    SetFocus(GetDlgItem(g_sync_settings_hwnd, IDC_SET_TARGET_EDIT));
    MSG msg{};
    while (g_sync_settings_hwnd != nullptr && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if ((msg.hwnd == g_sync_settings_hwnd || IsChild(g_sync_settings_hwnd, msg.hwnd)) &&
            IsDialogMessageW(g_sync_settings_hwnd, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
}

void apply_ntp_filter_settings_dialog(HWND dlg)
{
    NtpFilterSettings settings;
    const bool okay =
        read_dialog_int(dlg, IDC_FILTER_HISTORY_EDIT, settings.history_samples) &&
        read_dialog_int(dlg, IDC_FILTER_JITTER_EDIT, settings.jitter_window_samples) &&
        read_dialog_int(dlg, IDC_FILTER_AVG_TRIM_EDIT, settings.delta_average_trim_count) &&
        read_dialog_int(dlg, IDC_FILTER_AVG_TRIM_MIN_EDIT, settings.delta_average_trim_min_samples) &&
        read_dialog_int(dlg, IDC_FILTER_DELAY_WINDOW_EDIT, settings.display_delay.window_samples) &&
        read_dialog_int(dlg, IDC_FILTER_DELAY_WARMUP_EDIT, settings.display_delay.warmup_samples) &&
        read_dialog_double(dlg, IDC_FILTER_DELAY_EARLY_EDIT, settings.display_delay.early_limit_ms) &&
        read_dialog_double(dlg, IDC_FILTER_DELAY_MIN_EDIT, settings.display_delay.minimum_limit_ms) &&
        read_dialog_double(dlg, IDC_FILTER_DELAY_FACTOR_EDIT, settings.display_delay.median_multiplier) &&
        read_dialog_int(dlg, IDC_FILTER_OFFSET_WINDOW_EDIT, settings.offset.window_samples) &&
        read_dialog_int(dlg, IDC_FILTER_OFFSET_WARMUP_EDIT, settings.offset.warmup_samples) &&
        read_dialog_double(dlg, IDC_FILTER_OFFSET_EARLY_EDIT, settings.offset.early_limit_ms) &&
        read_dialog_double(dlg, IDC_FILTER_OFFSET_MIN_EDIT, settings.offset.minimum_limit_ms) &&
        read_dialog_double(dlg, IDC_FILTER_OFFSET_MAD_EDIT, settings.offset.mad_multiplier) &&
        read_dialog_int(dlg, IDC_FILTER_SYNC_DELAY_WINDOW_EDIT, settings.sync_delay.window_samples) &&
        read_dialog_int(dlg, IDC_FILTER_SYNC_DELAY_WARMUP_EDIT, settings.sync_delay.warmup_samples) &&
        read_dialog_double(dlg, IDC_FILTER_SYNC_DELAY_EARLY_EDIT, settings.sync_delay.early_limit_ms) &&
        read_dialog_double(dlg, IDC_FILTER_SYNC_DELAY_MIN_EDIT, settings.sync_delay.minimum_limit_ms) &&
        read_dialog_double(dlg, IDC_FILTER_SYNC_DELAY_FACTOR_EDIT, settings.sync_delay.median_multiplier) &&
        read_dialog_int(dlg, IDC_FILTER_SYNC_INTERVAL_EDIT, settings.sync_min_interval_ms) &&
        read_dialog_int(dlg, IDC_FILTER_QUERY_TIMEOUT_EDIT, settings.query_timeout_ms) &&
        ntp_filter_settings_valid(settings);
    if (!okay)
    {
        MessageBoxW(dlg,
            L"Check the NTP filter settings:\r\n"
            L"- History: 20..2000 samples; jitter window: 2..2000 samples.\r\n"
            L"- Average trim: 0..20 each side, trim start must be at least 2 x trim + 1 and <= history.\r\n"
            L"- Delay and offset windows: 2..64 samples; warm-up below the window (offset warm-up >= 1).\r\n"
            L"- Limits: 0..100000 ms; multipliers: 0.001..1000.\r\n"
            L"- Sync interval: 100..60000 ms; query timeout: 200..60000 ms.",
            L"NTP filter settings", MB_OK | MB_ICONWARNING);
        return;
    }
    const NtpFilterSettings old = ntp_filter_settings_snapshot();
    store_ntp_filter_settings(settings);
    save_ntp_filter_settings();
    if (!ntp_filter_settings_equal(old, settings))
    {
        g_history.clear();
#if NTP_LEO_ENABLED
        g_compare_history.clear();
#endif
        const int reference_count = g_reference_count_for_run;
        clear_reference_runtime();
        g_reference_count_for_run = reference_count;
        g_ntp_filter_generation.fetch_add(1, std::memory_order_acq_rel);
        if (g_hwnd != nullptr)
            InvalidateRect(g_hwnd, &g_chart_rect, FALSE);
    }
    DestroyWindow(dlg);
}

LRESULT CALLBACK ntp_filters_window_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        RECT client{};
        GetClientRect(hwnd, &client);
        const int margin = DP(18);
        const int column_gap = DP(24);
        const int column_width = (client.right - 2 * margin - column_gap) / 2;
        const int edit_width = DP(92);
        const int row_height = DP(27);
        const int right_x = margin + column_width + column_gap;
        const NtpFilterSettings settings = ntp_filter_settings_snapshot();
        static const wchar_t* const filter_help[] = {
            L"Recent primary NTP samples kept for the main chart and Delta avg (default 200, range 20..2000). Older samples drop out; changing it clears the NTP history.",
            L"Accepted delay changes averaged into Jitter (default 100, range 2..2000). A larger window smooths the Jitter trace and reacts more slowly.",
            L"Highest and lowest accepted Deltas dropped from Delta avg, per side (default 1, range 0..20). Trimming needs at least 2 x trim + 1 samples.",
            L"Accepted Deltas required before Delta avg starts trimming (default 5, no larger than History). Must be at least 2 x trim + 1 when trimming.",
            L"Recent delays used by the median-adaptive display gate (default 15, range 2..64). A larger window resists bursts of delayed replies better.",
            L"First replies judged by the fixed early limit before the adaptive gate starts (default 4). Must be smaller than the window.",
            L"Delay limit during warm-up, in milliseconds (default 10). Replies above it are ignored by the display, Delta avg, and Jitter.",
            L"Minimum value of the adaptive delay limit, in milliseconds (default 5). The steady-state limit is max(minimum, multiplier x median delay).",
            L"Multiplier on the median delay for the adaptive limit (default 4x, range 0.001..1000). Higher values accept more jittery replies.",
            L"Recent offsets used to judge a new offset (default 5, range 2..64). A larger window makes clock-step rejection more stable.",
            L"First offsets compared with the preceding offset before the MAD gate starts (default 1, at least 1 and below the window).",
            L"Allowed adjacent-offset change during offset warm-up, in milliseconds (default 100). Larger jumps are ignored as clock-step outliers.",
            L"Minimum value of the adaptive offset limit, in milliseconds (default 100). The steady-state limit is max(minimum, MAD multiplier x MAD).",
            L"Multiplier on the median absolute deviation of offsets (default 8x). Higher values accept more natural offset variation before marking an outlier.",
            L"Recent delays used by the stricter clock-sync gate (default 15, range 2..64). Only replies passing it are used to set the clock.",
            L"First NTP replies judged by the clock-sync early limit before its adaptive gate starts (default 4, below the window).",
            L"Clock-sync delay limit during warm-up, in milliseconds (default 10). Replies above it are not used for clock correction.",
            L"Minimum value of the clock-sync delay limit, in milliseconds (default 4). The steady-state limit is max(minimum, multiplier x median delay).",
            L"Multiplier on the median delay for the clock-sync limit (default 3x). Lower values are stricter before applying a clock correction.",
            L"Minimum time between NTP clock corrections, in milliseconds (default 1000, range 100..60000). Higher values reduce how often the clock can be adjusted.",
            L"How long to wait for an NTP reply, in milliseconds (default 3000, range 200..60000). Short timeouts drop slow replies sooner.",
        };
        wchar_t text[64] = {};
        auto add_section = [&](int x, int& y, const wchar_t* label)
        {
            HWND title = create_settings_control(hwnd, L"STATIC", label, SS_NOPREFIX,
                                                 0, 0, x, y, column_width, DP(18));
            if (title != nullptr)
                SendMessageW(title, WM_SETFONT, reinterpret_cast<WPARAM>(g_font_bold), TRUE);
            y += DP(22);
        };
        auto add_row = [&](int x, int& y, const wchar_t* label, int id)
        {
            const int edit_x = x + column_width - edit_width;
            HWND label_control = create_settings_control(hwnd, L"STATIC", label, SS_NOPREFIX, 0, 0,
                                    x, y + DP(4), edit_x - x - DP(8), DP(18));
            HWND edit_control = create_settings_control(hwnd, L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL,
                                    WS_EX_CLIENTEDGE, id, edit_x, y, edit_width, DP(23));
            const int help_index = id - IDC_FILTER_HISTORY_EDIT;
            const int help_count = static_cast<int>(sizeof(filter_help) / sizeof(filter_help[0]));
            if (help_index >= 0 && help_index < help_count)
            {
                add_settings_tooltip(hwnd, label_control, filter_help[help_index]);
                add_settings_tooltip(hwnd, edit_control, filter_help[help_index]);
            }
            y += row_height;
        };
        auto set_int = [&](int id, int value)
        {
            std::swprintf(text, 64, L"%d", value);
            if (HWND edit = GetDlgItem(hwnd, id))
                SetWindowTextW(edit, text);
        };
        auto set_double = [&](int id, double value)
        {
            std::swprintf(text, 64, L"%.6g", value);
            if (HWND edit = GetDlgItem(hwnd, id))
                SetWindowTextW(edit, text);
        };

        int y = DP(14);
        add_section(margin, y, L"History and Delta average");
        add_row(margin, y, L"History samples:", IDC_FILTER_HISTORY_EDIT);
        add_row(margin, y, L"Jitter window, samples:", IDC_FILTER_JITTER_EDIT);
        add_row(margin, y, L"Delta avg trim each side:", IDC_FILTER_AVG_TRIM_EDIT);
        add_row(margin, y, L"Trim starts at samples:", IDC_FILTER_AVG_TRIM_MIN_EDIT);
        set_int(IDC_FILTER_HISTORY_EDIT, settings.history_samples);
        set_int(IDC_FILTER_JITTER_EDIT, settings.jitter_window_samples);
        set_int(IDC_FILTER_AVG_TRIM_EDIT, settings.delta_average_trim_count);
        set_int(IDC_FILTER_AVG_TRIM_MIN_EDIT, settings.delta_average_trim_min_samples);

        y += DP(6);
        add_section(margin, y, L"Display delay gate");
        add_row(margin, y, L"Window, samples:", IDC_FILTER_DELAY_WINDOW_EDIT);
        add_row(margin, y, L"Warm-up samples:", IDC_FILTER_DELAY_WARMUP_EDIT);
        add_row(margin, y, L"Early limit, ms:", IDC_FILTER_DELAY_EARLY_EDIT);
        add_row(margin, y, L"Minimum limit, ms:", IDC_FILTER_DELAY_MIN_EDIT);
        add_row(margin, y, L"Median multiplier:", IDC_FILTER_DELAY_FACTOR_EDIT);
        set_int(IDC_FILTER_DELAY_WINDOW_EDIT, settings.display_delay.window_samples);
        set_int(IDC_FILTER_DELAY_WARMUP_EDIT, settings.display_delay.warmup_samples);
        set_double(IDC_FILTER_DELAY_EARLY_EDIT, settings.display_delay.early_limit_ms);
        set_double(IDC_FILTER_DELAY_MIN_EDIT, settings.display_delay.minimum_limit_ms);
        set_double(IDC_FILTER_DELAY_FACTOR_EDIT, settings.display_delay.median_multiplier);

        int ry = DP(14);
        add_section(right_x, ry, L"Offset gate");
        add_row(right_x, ry, L"Window, samples:", IDC_FILTER_OFFSET_WINDOW_EDIT);
        add_row(right_x, ry, L"Warm-up samples:", IDC_FILTER_OFFSET_WARMUP_EDIT);
        add_row(right_x, ry, L"Early limit, ms:", IDC_FILTER_OFFSET_EARLY_EDIT);
        add_row(right_x, ry, L"Minimum limit, ms:", IDC_FILTER_OFFSET_MIN_EDIT);
        add_row(right_x, ry, L"MAD multiplier:", IDC_FILTER_OFFSET_MAD_EDIT);
        set_int(IDC_FILTER_OFFSET_WINDOW_EDIT, settings.offset.window_samples);
        set_int(IDC_FILTER_OFFSET_WARMUP_EDIT, settings.offset.warmup_samples);
        set_double(IDC_FILTER_OFFSET_EARLY_EDIT, settings.offset.early_limit_ms);
        set_double(IDC_FILTER_OFFSET_MIN_EDIT, settings.offset.minimum_limit_ms);
        set_double(IDC_FILTER_OFFSET_MAD_EDIT, settings.offset.mad_multiplier);

        ry += DP(6);
        add_section(right_x, ry, L"Clock-sync delay gate");
        add_row(right_x, ry, L"Window, samples:", IDC_FILTER_SYNC_DELAY_WINDOW_EDIT);
        add_row(right_x, ry, L"Warm-up samples:", IDC_FILTER_SYNC_DELAY_WARMUP_EDIT);
        add_row(right_x, ry, L"Early limit, ms:", IDC_FILTER_SYNC_DELAY_EARLY_EDIT);
        add_row(right_x, ry, L"Minimum limit, ms:", IDC_FILTER_SYNC_DELAY_MIN_EDIT);
        add_row(right_x, ry, L"Median multiplier:", IDC_FILTER_SYNC_DELAY_FACTOR_EDIT);
        set_int(IDC_FILTER_SYNC_DELAY_WINDOW_EDIT, settings.sync_delay.window_samples);
        set_int(IDC_FILTER_SYNC_DELAY_WARMUP_EDIT, settings.sync_delay.warmup_samples);
        set_double(IDC_FILTER_SYNC_DELAY_EARLY_EDIT, settings.sync_delay.early_limit_ms);
        set_double(IDC_FILTER_SYNC_DELAY_MIN_EDIT, settings.sync_delay.minimum_limit_ms);
        set_double(IDC_FILTER_SYNC_DELAY_FACTOR_EDIT, settings.sync_delay.median_multiplier);

        ry += DP(6);
        add_section(right_x, ry, L"Clock-sync timing");
        add_row(right_x, ry, L"Min interval, ms:", IDC_FILTER_SYNC_INTERVAL_EDIT);
        add_row(right_x, ry, L"Query timeout, ms:", IDC_FILTER_QUERY_TIMEOUT_EDIT);
        set_int(IDC_FILTER_SYNC_INTERVAL_EDIT, settings.sync_min_interval_ms);
        set_int(IDC_FILTER_QUERY_TIMEOUT_EDIT, settings.query_timeout_ms);
        create_settings_control(hwnd, L"BUTTON", L"OK", WS_TABSTOP | BS_DEFPUSHBUTTON,
                                0, IDC_FILTER_OK_BUTTON, client.right - DP(196), client.bottom - DP(38),
                                DP(84), DP(27));
        create_settings_control(hwnd, L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON,
                                0, IDC_FILTER_CANCEL_BUTTON, client.right - DP(104), client.bottom - DP(38),
                                DP(84), DP(27));
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_FILTER_OK_BUTTON || LOWORD(wParam) == IDOK)
        {
            apply_ntp_filter_settings_dialog(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDC_FILTER_CANCEL_BUTTON || LOWORD(wParam) == IDCANCEL)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        remove_settings_tooltips(hwnd);
        if (g_ntp_filters_hwnd == hwnd)
            g_ntp_filters_hwnd = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

void show_ntp_filters_dialog(HWND owner)
{
    if (g_ntp_filters_hwnd != nullptr && IsWindow(g_ntp_filters_hwnd))
    {
        ShowWindow(g_ntp_filters_hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_ntp_filters_hwnd);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = ntp_filters_window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszClassName = L"NtpClientNtpFilters";
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rect{0, 0, DP(720), DP(472)};
    AdjustWindowRectEx(&rect, style, FALSE, WS_EX_DLGMODALFRAME);
    const int window_width = rect.right - rect.left;
    const int window_height = rect.bottom - rect.top;
    RECT owner_rect{};
    GetWindowRect(owner, &owner_rect);
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - window_width) / 2;
    int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - window_height) / 2;
    if (x < work_area.left) x = work_area.left;
    if (y < work_area.top) y = work_area.top;
    if (x + window_width > work_area.right) x = work_area.right - window_width;
    if (y + window_height > work_area.bottom) y = work_area.bottom - window_height;
    g_ntp_filters_hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"NtpClientNtpFilters",
                                          L"NTP filter settings", style, x, y,
                                          window_width, window_height, owner, nullptr, instance, nullptr);
    if (g_ntp_filters_hwnd == nullptr)
        return;
    EnableWindow(owner, FALSE);
    ShowWindow(g_ntp_filters_hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_ntp_filters_hwnd);
    SetFocus(GetDlgItem(g_ntp_filters_hwnd, IDC_FILTER_HISTORY_EDIT));
    MSG msg{};
    while (g_ntp_filters_hwnd != nullptr && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if ((msg.hwnd == g_ntp_filters_hwnd || IsChild(g_ntp_filters_hwnd, msg.hwnd)) &&
            IsDialogMessageW(g_ntp_filters_hwnd, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
}

void set_dialog_text_if_changed(HWND dlg, int id, const wchar_t* text)
{
    HWND control = GetDlgItem(dlg, id);
    if (control == nullptr)
        return;
    wchar_t current[256] = {};
    GetWindowTextW(control, current, 256);
    if (std::wcscmp(current, text) != 0)
        SetWindowTextW(control, text);
}

void update_ntp_servers_dialog(HWND dlg)
{
    if (dlg == nullptr || !IsWindow(dlg))
        return;
    const ConsensusUiSnapshot consensus = read_consensus_state();
    int usable_count = 0;
    double min_offset = std::numeric_limits<double>::max();
    double max_offset = std::numeric_limits<double>::lowest();
    for (int i = 0; i < NTP_MAX_SERVERS; ++i)
    {
        const ReferenceRuntime& runtime = g_reference_runtime[i];
        wchar_t status[64] = L"--";
        if (i < g_server_list.count)
        {
            if (!runtime.has_attempt)
                std::wcscpy(status, g_running ? L"waiting" : L"not sampled");
            else if (runtime.status != NtpQueryStatus::Ok)
                std::wcscpy(status, ntp_status_text(runtime.status));
            else if (!runtime.current_usable)
                std::wcscpy(status, L"outlier ignored");
            else if (consensus.evaluated && consensus.excluded[i])
                std::wcscpy(status, L"no consensus");
            else
                std::wcscpy(status, L"OK");
        }
        set_dialog_text_if_changed(dlg, IDC_NTP_REF_STATUS_1 + i, status);
        wchar_t polls[24] = L"--";
        if (runtime.has_attempt)
            std::swprintf(polls, 24, L"%u", runtime.polls);
        set_dialog_text_if_changed(dlg, IDC_NTP_REF_POLLS_1 + i, polls);

        wchar_t offset[32] = L"--";
        wchar_t delay[32] = L"--";
        wchar_t difference[32] = L"--";
        if (runtime.has_usable)
        {
            std::swprintf(offset, 32, L"%+.3f", runtime.offset_ms);
            std::swprintf(delay, 32, L"%.3f", runtime.delay_ms);
        }
        if (runtime.has_usable && g_reference_runtime[0].has_usable)
            std::swprintf(difference, 32, L"%+.3f",
                          runtime.offset_ms - g_reference_runtime[0].offset_ms);
        set_dialog_text_if_changed(dlg, IDC_NTP_REF_OFFSET_1 + i, offset);
        set_dialog_text_if_changed(dlg, IDC_NTP_REF_DELAY_1 + i, delay);
        set_dialog_text_if_changed(dlg, IDC_NTP_REF_DIFF_1 + i, difference);

        if (i < g_reference_count_for_run && runtime.has_usable)
        {
            ++usable_count;
            min_offset = std::min(min_offset, runtime.offset_ms);
            max_offset = std::max(max_offset, runtime.offset_ms);
        }
    }

    // Consensus verdict line: what the majority intersection decided.
    const int configured = g_server_list.count;
    const wchar_t* monitoring = consensus.sync_enabled ? L"" : L" (monitoring only)";
    wchar_t consensus_text[224] = {};
    if (!consensus.evaluated)
    {
        std::wcscpy(consensus_text, g_running
                    ? L"Consensus: waiting for usable reference samples"
                    : L"Consensus: run stopped");
    }
    else if (consensus.status == NtpConsensusStatus::Ok)
    {
        std::swprintf(consensus_text, 224,
                      L"Consensus: combined %+.3f ms from %d of %d fresh references (overlap %.3f..%+.3f ms)%s",
                      consensus.offset_ms, consensus.truechimer_count, consensus.source_count,
                      consensus.consensus_low_ms, consensus.consensus_high_ms, monitoring);
    }
    else if (consensus.status == NtpConsensusStatus::NoConsensus)
    {
        std::swprintf(consensus_text, 224,
                      L"No consensus: best agreement %d of %d fresh references (need %d) - clock not synced%s",
                      consensus.best_agreement, consensus.source_count, consensus.majority_needed,
                      monitoring);
    }
    else if (configured < consensus.min_sources)
    {
        std::swprintf(consensus_text, 224,
                      L"Consensus standby: %d reference%s configured, consensus needs %d - primary-only fallback%s",
                      configured, configured == 1 ? L"" : L"s", consensus.min_sources, monitoring);
    }
    else
    {
        std::swprintf(consensus_text, 224,
                      L"Consensus standby: %d of %d references fresh (need %d) - waiting for the rest%s",
                      consensus.source_count, configured, consensus.min_sources, monitoring);
    }
    set_dialog_text_if_changed(dlg, IDC_NTP_REF_CONSENSUS, consensus_text);

    wchar_t summary[128] = {};
    if (usable_count >= 2)
        std::swprintf(summary, 128,
                      L"Latest usable spread: %.3f ms across %d references",
                      max_offset - min_offset, usable_count);
    else if (usable_count == 1)
        std::wcscpy(summary, L"Latest usable spread: one reference only");
    else
        std::wcscpy(summary, L"Waiting for usable reference samples");
    set_dialog_text_if_changed(dlg, IDC_NTP_REF_SUMMARY, summary);
}

void apply_ntp_servers_dialog(HWND dlg)
{
    if (g_running)
    {
        DestroyWindow(dlg);
        return;
    }
    NtpServerList next;
    if (g_server_list.interval_ms[0] >= kMinIntervalMs &&
        g_server_list.interval_ms[0] <= kMaxIntervalMs)
        next.interval_ms[0] = g_server_list.interval_ms[0];
    bool saw_blank = false;
    for (int i = 0; i < NTP_MAX_SERVERS; ++i)
    {
        const int edit_id = IDC_NTP_SERVER_EDIT_1 + i;
        wchar_t text[256] = {};
        GetDlgItemTextW(dlg, edit_id, text, 256);
        trim_spaces(text);
        if (text[0] == L'\0')
        {
            saw_blank = true;
            continue;
        }
        if (saw_blank || !ntp_server_list_add(next, text))
        {
            MessageBoxW(dlg,
                        L"Check the NTP server entries. Use up to five unique host names or addresses, "
                        L"without spaces, and fill the rows from top to bottom without gaps.",
                        L"NTP servers", MB_OK | MB_ICONWARNING);
            SetFocus(GetDlgItem(dlg, edit_id));
            return;
        }
        const int interval_id = IDC_NTP_SERVER_INTERVAL_1 + i;
        unsigned interval_ms = 0;
        if (!read_interval(GetDlgItem(dlg, interval_id), interval_ms))
        {
            wchar_t message[220] = {};
            std::swprintf(message, 220,
                          L"Poll interval must be a whole number from %u to %u ms for each server.",
                          kMinIntervalMs, kMaxIntervalMs);
            MessageBoxW(dlg, message, L"NTP servers", MB_OK | MB_ICONWARNING);
            SetFocus(GetDlgItem(dlg, interval_id));
            return;
        }
        next.interval_ms[next.count - 1] = interval_ms;
    }

    const bool changed = !ntp_server_list_equal(next, g_server_list);
    g_server_list = next;
    g_options.servers = next;
    if (g_server_edit != nullptr)
    {
        SetWindowTextW(g_server_edit, g_server_list.count > 0 ? g_server_list.servers[0] : L"");
        SendMessageW(g_server_edit, EM_SETREADONLY, g_server_list.count > 1 ? TRUE : FALSE, 0);
    }
    if (g_interval_edit != nullptr && g_server_list.interval_ms[0] != 0)
    {
        wchar_t primary_interval[32] = {};
        std::swprintf(primary_interval, 32, L"%u", g_server_list.interval_ms[0]);
        SetWindowTextW(g_interval_edit, primary_interval);
    }
    // Committing this dialog is an explicit configuration change, so it also
    // replaces any run-only --server / --interval command-line override.
    g_cli_override_server_settings = false;
    save_general_settings_from_controls();
    if (changed)
        clear_reference_runtime();
    if (g_hwnd != nullptr)
        InvalidateRect(g_hwnd, nullptr, FALSE);
    DestroyWindow(dlg);
}

LRESULT CALLBACK ntp_servers_window_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        RECT client{};
        GetClientRect(hwnd, &client);
        const int margin = DP(16);
        const int label_w = DP(88);
        const int edit_x = margin + label_w;
        const int edit_w = DP(190);
        const int interval_x = edit_x + edit_w + DP(6);
        const int interval_w = DP(88);
        const int status_x = interval_x + interval_w + DP(8);
        const int status_w = DP(120);
        const int polls_x = status_x + status_w + DP(4);
        const int polls_w = DP(46);
        const int offset_x = polls_x + polls_w + DP(4);
        const int offset_w = DP(85);
        const int delay_x = offset_x + offset_w + DP(4);
        const int delay_w = DP(80);
        const int diff_x = delay_x + delay_w + DP(4);
        const int diff_w = std::max(DP(80), static_cast<int>(client.right) - margin - diff_x);
        const wchar_t* intro = g_running
            ? L"Live comparison. With 3+ fresh references the clock follows the majority consensus; otherwise the primary leads.\r\n"
              L"Stop the run to edit the server addresses or intervals."
            : L"With 3+ fresh references the clock follows the majority consensus (falsetickers rejected); otherwise the primary leads.\r\n"
              L"Enter up to five servers; leave rows blank after the last server.";
        create_settings_control(hwnd, L"STATIC", intro, SS_NOPREFIX, 0, 0, margin, DP(12),
                                client.right - 2 * margin, DP(38));
        const int header_y = DP(57);
        HWND reference_header = create_settings_control(hwnd, L"STATIC", L"Reference",
                                SS_NOPREFIX, 0, 0, margin, header_y, label_w, DP(18));
        add_settings_tooltip(hwnd, reference_header,
            L"Server 1 (primary) sets the clock. Servers 2-5 are comparison-only references that are polled and charted but never set the clock.");
        HWND server_header = create_settings_control(hwnd, L"STATIC", L"NTP server", SS_NOPREFIX, 0, 0,
                                edit_x, header_y, edit_w, DP(18));
        add_settings_tooltip(hwnd, server_header,
            L"NTP host name or IP address. Server 1 sets the clock; servers 2-5 are comparison-only. Fill rows from top to bottom without gaps.");
        HWND interval_header = create_settings_control(hwnd, L"STATIC", L"Interval [ms]", SS_NOPREFIX | SS_RIGHT, 0, 0,
                                interval_x, header_y, interval_w, DP(18));
        add_settings_tooltip(hwnd, interval_header,
            L"Poll interval for this server in milliseconds (50..86400000). Server 1 mirrors the main window; added references default to 60000 ms.");
        HWND status_header = create_settings_control(hwnd, L"STATIC", L"Status", SS_NOPREFIX, 0, 0,
                                status_x, header_y, status_w, DP(18));
        add_settings_tooltip(hwnd, status_header,
            L"Latest result for this reference. 'outlier ignored' means the last reply failed its delay gate, or the primary's offset gate. 'no consensus' means the reference's latest sample fell outside the majority overlap, so it is treated as a falseticker for this round and cannot steer the clock.");
        HWND polls_header = create_settings_control(hwnd, L"STATIC", L"Polls", SS_NOPREFIX | SS_RIGHT, 0, 0,
                                polls_x, header_y, polls_w, DP(18));
        add_settings_tooltip(hwnd, polls_header,
            L"Completed NTP queries for this reference since the run started.");
        HWND offset_header = create_settings_control(hwnd, L"STATIC", L"Offset [ms]", SS_NOPREFIX | SS_RIGHT, 0, 0,
                                offset_x, header_y, offset_w, DP(18));
        add_settings_tooltip(hwnd, offset_header,
            L"Latest usable clock offset in milliseconds; add it to the local clock.");
        HWND delay_header = create_settings_control(hwnd, L"STATIC", L"Delay [ms]", SS_NOPREFIX | SS_RIGHT, 0, 0,
                                delay_x, header_y, delay_w, DP(18));
        add_settings_tooltip(hwnd, delay_header,
            L"Latest usable round-trip delay in milliseconds after filtering.");
        HWND difference_header = create_settings_control(hwnd, L"STATIC", L"Offset - #1 [ms]", SS_NOPREFIX | SS_RIGHT, 0, 0,
                                diff_x, header_y, diff_w, DP(18));
        add_settings_tooltip(hwnd, difference_header,
            L"This reference's latest usable offset minus the primary's latest usable offset, in milliseconds.");

        const int row_y = DP(79);
        const int row_h = DP(30);
        for (int i = 0; i < NTP_MAX_SERVERS; ++i)
        {
            const wchar_t* server_help = i == 0
                ? L"Primary NTP server host name or IP address. Server 1 leads the clock when consensus is unavailable; with 3+ fresh references the combined consensus offset steers it. Its interval mirrors the main window."
                : L"Comparison reference host name or IP address. Servers 2-5 are polled as consensus references and charted, but never set the clock on their own.";
            const wchar_t* interval_help = i == 0
                ? L"Poll interval for server 1 in milliseconds (50..86400000). Mirrors the Primary interval on the main window."
                : L"Poll interval for this comparison reference in milliseconds (50..86400000). New rows default to 60000 ms.";
            const int y = row_y + i * row_h;
            wchar_t numbered[24] = {};
            if (i > 0)
                std::swprintf(numbered, 24, L"%d:", i + 1);
            HWND row_label = create_settings_control(hwnd, L"STATIC", i == 0 ? L"1 (primary):" : numbered,
                                    SS_NOPREFIX, 0, 0, margin, y + DP(4), label_w, DP(18));
            add_settings_tooltip(hwnd, row_label, server_help);
            const wchar_t* initial = i < g_server_list.count ? g_server_list.servers[i] : L"";
            HWND edit = create_settings_control(hwnd, L"EDIT", initial,
                WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                IDC_NTP_SERVER_EDIT_1 + i, edit_x, y, edit_w, DP(24));
            add_settings_tooltip(hwnd, edit, server_help);
            if (edit != nullptr)
            {
                SendMessageW(edit, EM_SETLIMITTEXT, NTP_SERVER_NAME_CHARS - 1, 0);
                EnableWindow(edit, !g_running);
            }
            const unsigned initial_interval = i == 0
                ? (g_server_list.interval_ms[0] != 0 ? g_server_list.interval_ms[0] : 2000U)
                : (i < g_server_list.count ? g_server_list.interval_ms[i] : 60000U);
            wchar_t interval_text[24] = {};
            std::swprintf(interval_text, 24, L"%u", initial_interval);
            HWND interval_edit = create_settings_control(hwnd, L"EDIT", interval_text,
                WS_TABSTOP | ES_AUTOHSCROLL | ES_NUMBER, WS_EX_CLIENTEDGE,
                IDC_NTP_SERVER_INTERVAL_1 + i, interval_x, y, interval_w, DP(24));
            add_settings_tooltip(hwnd, interval_edit, interval_help);
            if (interval_edit != nullptr)
            {
                SendMessageW(interval_edit, EM_SETLIMITTEXT, 9, 0);
                EnableWindow(interval_edit, !g_running);
            }
            create_settings_control(hwnd, L"STATIC", L"--", SS_ENDELLIPSIS | SS_NOPREFIX, 0,
                                    IDC_NTP_REF_STATUS_1 + i, status_x, y + DP(4), status_w, DP(18));
            create_settings_control(hwnd, L"STATIC", L"--", SS_RIGHT | SS_NOPREFIX, 0,
                                    IDC_NTP_REF_POLLS_1 + i, polls_x, y + DP(4), polls_w, DP(18));
            create_settings_control(hwnd, L"STATIC", L"--", SS_RIGHT | SS_NOPREFIX, 0,
                                    IDC_NTP_REF_OFFSET_1 + i, offset_x, y + DP(4), offset_w, DP(18));
            create_settings_control(hwnd, L"STATIC", L"--", SS_RIGHT | SS_NOPREFIX, 0,
                                    IDC_NTP_REF_DELAY_1 + i, delay_x, y + DP(4), delay_w, DP(18));
            create_settings_control(hwnd, L"STATIC", L"--", SS_RIGHT | SS_NOPREFIX, 0,
                                    IDC_NTP_REF_DIFF_1 + i, diff_x, y + DP(4), diff_w, DP(18));
        }

        const int consensus_y = row_y + NTP_MAX_SERVERS * row_h + DP(5);
        HWND consensus_line = create_settings_control(hwnd, L"STATIC", L"Consensus: waiting",
                             SS_NOPREFIX | SS_ENDELLIPSIS, 0, IDC_NTP_REF_CONSENSUS,
                             margin, consensus_y, client.right - 2 * margin, DP(20));
        add_settings_tooltip(hwnd, consensus_line,
            L"RFC 5905-style majority intersection over the fresh references. With a majority, the clock follows the weighted combination of the agreeing (truechimer) references; a reference outside the overlap is a falseticker and is excluded. Without a majority no correction is applied.");
        HWND summary = create_settings_control(hwnd, L"STATIC", L"Waiting for usable reference samples",
                                SS_NOPREFIX | SS_ENDELLIPSIS, 0, IDC_NTP_REF_SUMMARY,
                                margin, consensus_y + DP(22),
                                client.right - 2 * margin, DP(20));
        add_settings_tooltip(hwnd, summary,
            L"Spread between the minimum and maximum latest usable offsets across the active references.");
        create_settings_control(hwnd, L"BUTTON", g_running ? L"Close" : L"OK",
                                WS_TABSTOP | BS_DEFPUSHBUTTON, 0, IDC_NTP_SERVERS_OK,
                                client.right - DP(196), client.bottom - DP(38), DP(84), DP(27));
        HWND cancel = create_settings_control(hwnd, L"BUTTON", L"Cancel",
                                WS_TABSTOP | BS_PUSHBUTTON, 0, IDC_NTP_SERVERS_CANCEL,
                                client.right - DP(104), client.bottom - DP(38), DP(84), DP(27));
        if (g_running && cancel != nullptr)
            ShowWindow(cancel, SW_HIDE);
        update_ntp_servers_dialog(hwnd);
        SetTimer(hwnd, 1, 250, nullptr);
        return 0;
    }
    case WM_TIMER:
        update_ntp_servers_dialog(hwnd);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_NTP_SERVERS_OK || LOWORD(wParam) == IDOK)
        {
            apply_ntp_servers_dialog(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDC_NTP_SERVERS_CANCEL || LOWORD(wParam) == IDCANCEL)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        remove_settings_tooltips(hwnd);
        if (g_ntp_servers_hwnd == hwnd)
            g_ntp_servers_hwnd = nullptr;
        for (HWND& edit : g_ntp_server_edits)
            edit = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

void show_ntp_servers_dialog(HWND owner)
{
    if (g_ntp_servers_hwnd != nullptr && IsWindow(g_ntp_servers_hwnd))
    {
        ShowWindow(g_ntp_servers_hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_ntp_servers_hwnd);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = ntp_servers_window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszClassName = L"NtpClientNtpServers";
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rect{0, 0, DP(920), DP(334)};
    AdjustWindowRectEx(&rect, style, FALSE, WS_EX_DLGMODALFRAME);
    const int window_width = rect.right - rect.left;
    const int window_height = rect.bottom - rect.top;
    RECT owner_rect{};
    GetWindowRect(owner, &owner_rect);
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - window_width) / 2;
    int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - window_height) / 2;
    if (x < work_area.left) x = work_area.left;
    if (y < work_area.top) y = work_area.top;
    if (x + window_width > work_area.right) x = work_area.right - window_width;
    if (y + window_height > work_area.bottom) y = work_area.bottom - window_height;
    g_ntp_servers_hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"NtpClientNtpServers",
                                         L"NTP Servers & Comparison", style, x, y,
                                         window_width, window_height, owner, nullptr, instance, nullptr);
    if (g_ntp_servers_hwnd == nullptr)
        return;
    EnableWindow(owner, FALSE);
    ShowWindow(g_ntp_servers_hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_ntp_servers_hwnd);
    if (!g_running)
        SetFocus(GetDlgItem(g_ntp_servers_hwnd, IDC_NTP_SERVER_EDIT_1));
    MSG msg{};
    while (g_ntp_servers_hwnd != nullptr && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if ((msg.hwnd == g_ntp_servers_hwnd || IsChild(g_ntp_servers_hwnd, msg.hwnd)) &&
            IsDialogMessageW(g_ntp_servers_hwnd, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
}


// ---- Device settings dialog (Leo Bodnar Mini feature-report settings) ----
#if NTP_LEO_ENABLED

HWND g_device_settings_hwnd = nullptr;

struct DeviceDialogState
{
    GpsDoDeviceConfig config;
    bool loaded = false;
    wchar_t load_error[256] = {};
    bool blink_on = false;
};

void device_settings_copy_text(wchar_t* destination, size_t capacity, const wchar_t* source)
{
    if (destination == nullptr || capacity == 0)
        return;
    if (source == nullptr)
    {
        destination[0] = L'\0';
        return;
    }
    std::wcsncpy(destination, source, capacity - 1);
    destination[capacity - 1] = L'\0';
}

void device_settings_set_status(HWND dlg, const wchar_t* text)
{
    SetDlgItemTextW(dlg, IDC_DEV_STATUS, text);
}

bool device_settings_read_uint(HWND dlg, int id, uint32_t& value)
{
    wchar_t text[64] = {};
    GetDlgItemTextW(dlg, id, text, 64);
    wchar_t* end = nullptr;
    errno = 0;
    const unsigned long parsed = std::wcstoul(text, &end, 10);
    if (errno != 0 || end == text || *end != L'\0' || parsed > 0xFFFFFFFFUL)
        return false;
    value = static_cast<uint32_t>(parsed);
    return true;
}

bool device_settings_parse_int(const wchar_t* text, int& value)
{
    if (text == nullptr)
        return false;
    wchar_t* end = nullptr;
    errno = 0;
    const long parsed = std::wcstol(text, &end, 10);
    if (errno != 0 || end == text)
        return false;
    value = static_cast<int>(parsed);
    return true;
}

void device_settings_fill_timezone_combo(HWND combo)
{
    for (int quarters = -47; quarters <= 48; ++quarters)
    {
        wchar_t label[32] = {};
        if (quarters == 0)
            std::wcscpy(label, L"UTC");
        else
        {
            const int magnitude = quarters < 0 ? -quarters : quarters;
            std::swprintf(label, 32, L"UTC%s%02d:%02d", quarters < 0 ? L"-" : L"+",
                          magnitude / 4, (magnitude % 4) * 15);
        }
        SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label));
    }
}

void device_settings_device_backup_path(wchar_t* path, size_t capacity, const GpsDoDeviceConfig& config)
{
    wchar_t directory[MAX_PATH + 1] = {};
    if (config_directory(directory, MAX_PATH + 1))
    {
        std::swprintf(path, capacity, L"%ls\\device-backup-%ls.txt", directory,
                      config.serial[0] != L'\0' ? config.serial : L"device");
        return;
    }
    std::swprintf(path, capacity, L"device-backup-%ls.txt",
                  config.serial[0] != L'\0' ? config.serial : L"device");
}

void device_settings_fill_dialog(HWND dlg, const GpsDoDeviceConfig& config)
{
    wchar_t buffer[256] = {};
    if (config.firmware_raw != 0)
    {
        // The device packs the firmware version as BCD in VersionNumber
        // (0x0120 means 1.20), so decode the low byte digit-wise.
        const unsigned major = config.firmware_raw >> 8;
        const unsigned minor = ((config.firmware_raw & 0xF0U) >> 4) * 10U +
                               (config.firmware_raw & 0x0FU);
        std::swprintf(buffer, 256, L"Leo Bodnar Mini GPS Reference Clock  |  serial %ls  |  firmware %u.%02u",
                      config.serial[0] != L'\0' ? config.serial : L"(unknown)",
                      major, minor > 99U ? (config.firmware_raw & 0xFFU) : minor);
    }
    else
        std::swprintf(buffer, 256, L"Leo Bodnar Mini GPS Reference Clock  |  serial %ls",
                      config.serial[0] != L'\0' ? config.serial : L"(unknown)");
    SetDlgItemTextW(dlg, IDC_DEV_SERIAL, buffer);
    std::swprintf(buffer, 256, L"Current output: %u Hz", config.output_hz);
    SetDlgItemTextW(dlg, IDC_DEV_FREQ_STATUS, buffer);
    SetDlgItemInt(dlg, IDC_DEV_OUTPUT_EDIT, config.output_hz, FALSE);
    SetDlgItemInt(dlg, IDC_DEV_FIN_EDIT, config.fin_hz, FALSE);
    CheckDlgButton(dlg, IDC_DEV_OUTPUT_CHECK, config.output_enabled ? BST_CHECKED : BST_UNCHECKED);
    const int drive_index = config.drive_ma >= 8 ? config.drive_ma / 8 - 1 : 0;
    SendDlgItemMessageW(dlg, IDC_DEV_DRIVE_COMBO, CB_SETCURSEL,
                        static_cast<WPARAM>(drive_index), 0);
    SetDlgItemInt(dlg, IDC_DEV_N3_EDIT, config.n3, FALSE);
    SetDlgItemInt(dlg, IDC_DEV_N2HS_EDIT, config.n2_hs, FALSE);
    SetDlgItemInt(dlg, IDC_DEV_N2LS_EDIT, config.n2_ls, FALSE);
    SetDlgItemInt(dlg, IDC_DEV_N1HS_EDIT, config.n1_hs, FALSE);
    SetDlgItemInt(dlg, IDC_DEV_NC1LS_EDIT, config.nc1_ls, FALSE);
    SetDlgItemInt(dlg, IDC_DEV_NC2LS_EDIT, config.nc2_ls, FALSE);
    SetDlgItemInt(dlg, IDC_DEV_BW_EDIT, config.bw, FALSE);
    // Skew is signed: SetDlgItemInt would print negatives as huge unsigneds.
    {
        wchar_t skew_text[16];
        std::swprintf(skew_text, 16, L"%d", static_cast<int>(config.skew));
        SetDlgItemTextW(dlg, IDC_DEV_SKEW_EDIT, skew_text);
    }
    CheckDlgButton(dlg, IDC_DEV_TC_CHECK, config.timecode_enabled ? BST_CHECKED : BST_UNCHECKED);
    const int framerate_index = config.timecode_framerate <= 2 ? config.timecode_framerate : 1;
    SendDlgItemMessageW(dlg, IDC_DEV_TC_FRAMERATE_COMBO, CB_SETCURSEL,
                        static_cast<WPARAM>(framerate_index), 0);
    const int timezone_index = gpsdo_timezone_combo_index(config.timezone_quarters);
    SendDlgItemMessageW(dlg, IDC_DEV_TC_TIMEZONE_COMBO, CB_SETCURSEL,
                        static_cast<WPARAM>(timezone_index), 0);
    if (!config.timecode_fields_known)
        SetDlgItemTextW(dlg, IDC_DEV_TC_NOTE,
                        L"Timecode values from the device are not decoded cleanly (never configured?). "
                        L"Writing timecode settings is not implemented yet.");
}

void device_settings_apply_from_dialog(HWND dlg, DeviceDialogState& state)
{
    GpsDoDeviceConfig desired = state.config;
    uint32_t value = 0;
    if (device_settings_read_uint(dlg, IDC_DEV_FIN_EDIT, value))
        desired.fin_hz = value;
    if (device_settings_read_uint(dlg, IDC_DEV_N3_EDIT, value))
        desired.n3 = value;
    if (device_settings_read_uint(dlg, IDC_DEV_N2HS_EDIT, value))
        desired.n2_hs = value;
    if (device_settings_read_uint(dlg, IDC_DEV_N2LS_EDIT, value))
        desired.n2_ls = value;
    if (device_settings_read_uint(dlg, IDC_DEV_N1HS_EDIT, value))
        desired.n1_hs = value;
    if (device_settings_read_uint(dlg, IDC_DEV_NC1LS_EDIT, value))
        desired.nc1_ls = value;
    if (device_settings_read_uint(dlg, IDC_DEV_NC2LS_EDIT, value))
        desired.nc2_ls = value;
    if (device_settings_read_uint(dlg, IDC_DEV_BW_EDIT, value))
        desired.bw = static_cast<uint8_t>(value > 255 ? 255 : value);
    int skew = 0;
    if (read_dialog_int(dlg, IDC_DEV_SKEW_EDIT, skew))
    {
        if (skew < -128) skew = -128;
        if (skew > 127) skew = 127;
        desired.skew = static_cast<int8_t>(skew);
    }
    desired.output_enabled =
        IsDlgButtonChecked(dlg, IDC_DEV_OUTPUT_CHECK) == BST_CHECKED;
    const LRESULT drive_index =
        SendDlgItemMessageW(dlg, IDC_DEV_DRIVE_COMBO, CB_GETCURSEL, 0, 0);
    if (drive_index >= 0 && drive_index <= 3)
        desired.drive_ma = static_cast<uint8_t>((static_cast<int>(drive_index) + 1) * 8);
    // Timecode controls are read-only until the device write command is
    // identified; desired keeps the loaded timecode values.

    wchar_t error[512] = {};
    if (gpsdo_write_device_config(desired, error, sizeof(error) / sizeof(error[0])))
    {
        GpsDoDeviceConfig fresh;
        wchar_t read_error[256] = {};
        if (gpsdo_read_device_config(fresh, read_error, sizeof(read_error) / sizeof(read_error[0])))
        {
            state.config = fresh;
            state.loaded = true;
            device_settings_fill_dialog(dlg, fresh);
            device_settings_set_status(dlg, L"Applied and verified by readback.");
        }
        else
            device_settings_set_status(dlg, L"Settings were applied, but the readback failed.");
    }
    else
        device_settings_set_status(dlg, error);
}

void device_settings_save_backup(HWND dlg, DeviceDialogState& state)
{
    wchar_t path[MAX_PATH + 1] = {};
    device_settings_device_backup_path(path, MAX_PATH + 1, state.config);
    std::FILE* file = _wfopen(path, L"wt, ccs=UTF-8");
    if (file == nullptr)
    {
        device_settings_set_status(dlg, L"Could not write the backup file.");
        return;
    }
    const GpsDoDeviceConfig& config = state.config;
    std::fwprintf(file, L"NTPCLIENT_DEVICE_BACKUP v1\n");
    std::fwprintf(file, L"serial=%ls\n", config.serial);
    std::fwprintf(file, L"firmware=%u\n", config.firmware_raw);
    std::fwprintf(file, L"fin_hz=%u\n", config.fin_hz);
    std::fwprintf(file, L"n3=%u\n", config.n3);
    std::fwprintf(file, L"n2_hs=%u\n", config.n2_hs);
    std::fwprintf(file, L"n2_ls=%u\n", config.n2_ls);
    std::fwprintf(file, L"n1_hs=%u\n", config.n1_hs);
    std::fwprintf(file, L"nc1_ls=%u\n", config.nc1_ls);
    std::fwprintf(file, L"nc2_ls=%u\n", config.nc2_ls);
    std::fwprintf(file, L"skew=%d\n", static_cast<int>(config.skew));
    std::fwprintf(file, L"bw=%u\n", config.bw);
    std::fwprintf(file, L"output_enabled=%d\n", config.output_enabled ? 1 : 0);
    std::fwprintf(file, L"drive_ma=%u\n", config.drive_ma);
    std::fwprintf(file, L"timecode_enabled=%d\n", config.timecode_enabled ? 1 : 0);
    std::fwprintf(file, L"timecode_framerate=%u\n", config.timecode_framerate);
    std::fwprintf(file, L"timezone_quarters=%d\n", config.timezone_quarters);
    std::fwprintf(file, L"raw=");
    for (size_t i = 0; i < sizeof(config.raw); ++i)
        std::fwprintf(file, L"%02x", config.raw[i]);
    std::fwprintf(file, L"\n");
    std::fclose(file);
    device_settings_set_status(dlg, L"Backup saved.");
}

bool device_settings_backup_get_uint(const wchar_t* line, uint32_t& value)
{
    wchar_t* end = nullptr;
    errno = 0;
    const unsigned long parsed = std::wcstoul(line, &end, 10);
    if (errno != 0 || end == line)
        return false;
    value = static_cast<uint32_t>(parsed);
    return true;
}

void device_settings_restore_backup(HWND dlg, DeviceDialogState& state)
{
    wchar_t path[MAX_PATH + 1] = {};
    device_settings_device_backup_path(path, MAX_PATH + 1, state.config);
    std::FILE* file = _wfopen(path, L"rt, ccs=UTF-8");
    if (file == nullptr)
    {
        device_settings_set_status(dlg, L"No backup file found for this device yet.");
        return;
    }
    wchar_t line[512] = {};
    if (std::fgetws(line, 512, file) == nullptr ||
        std::wcsncmp(line, L"NTPCLIENT_DEVICE_BACKUP v1", 24) != 0)
    {
        std::fclose(file);
        device_settings_set_status(dlg, L"The backup file is not a device backup.");
        return;
    }
    GpsDoDeviceConfig restored = state.config;
    while (std::fgetws(line, 512, file) != nullptr)
    {
        size_t length = std::wcslen(line);
        while (length > 0 && (line[length - 1] == L'\r' || line[length - 1] == L'\n'))
            line[--length] = L'\0';
        uint32_t value = 0;
        if (std::wcsncmp(line, L"serial=", 7) == 0)
            device_settings_copy_text(restored.serial, 40, line + 7);
        else if (std::wcsncmp(line, L"firmware=", 9) == 0 && device_settings_backup_get_uint(line + 9, value))
            restored.firmware_raw = value;
        else if (std::wcsncmp(line, L"fin_hz=", 7) == 0 && device_settings_backup_get_uint(line + 7, value))
            restored.fin_hz = value;
        else if (std::wcsncmp(line, L"n3=", 3) == 0 && device_settings_backup_get_uint(line + 3, value))
            restored.n3 = value;
        else if (std::wcsncmp(line, L"n2_hs=", 6) == 0 && device_settings_backup_get_uint(line + 6, value))
            restored.n2_hs = value;
        else if (std::wcsncmp(line, L"n2_ls=", 6) == 0 && device_settings_backup_get_uint(line + 6, value))
            restored.n2_ls = value;
        else if (std::wcsncmp(line, L"n1_hs=", 6) == 0 && device_settings_backup_get_uint(line + 6, value))
            restored.n1_hs = value;
        else if (std::wcsncmp(line, L"nc1_ls=", 7) == 0 && device_settings_backup_get_uint(line + 7, value))
            restored.nc1_ls = value;
        else if (std::wcsncmp(line, L"nc2_ls=", 7) == 0 && device_settings_backup_get_uint(line + 7, value))
            restored.nc2_ls = value;
        else if (std::wcsncmp(line, L"skew=", 5) == 0)
        {
            int skew = 0;
            if (device_settings_parse_int(line + 5, skew))
            {
                if (skew < -128) skew = -128;
                if (skew > 127) skew = 127;
                restored.skew = static_cast<int8_t>(skew);
            }
        }
        else if (std::wcsncmp(line, L"bw=", 3) == 0 && device_settings_backup_get_uint(line + 3, value))
            restored.bw = static_cast<uint8_t>(value > 255 ? 255 : value);
        else if (std::wcsncmp(line, L"output_enabled=", 15) == 0)
            restored.output_enabled = line[15] == '1';
        else if (std::wcsncmp(line, L"drive_ma=", 9) == 0 && device_settings_backup_get_uint(line + 9, value))
            restored.drive_ma = static_cast<uint8_t>(value);
        else if (std::wcsncmp(line, L"timecode_enabled=", 17) == 0)
            restored.timecode_enabled = line[17] == '1';
        else if (std::wcsncmp(line, L"timecode_framerate=", 19) == 0 && device_settings_backup_get_uint(line + 19, value))
            restored.timecode_framerate = static_cast<uint8_t>(value);
        else if (std::wcsncmp(line, L"timezone_quarters=", 18) == 0)
        {
            int quarters = 0;
            if (device_settings_parse_int(line + 18, quarters))
                restored.timezone_quarters = quarters;
        }
        else if (std::wcsncmp(line, L"raw=", 4) == 0)
        {
            const wchar_t* hex = line + 4;
            const size_t hex_length = std::wcslen(hex);
            if (hex_length == sizeof(restored.raw) * 2)
            {
                bool valid = true;
                for (size_t i = 0; i < sizeof(restored.raw); ++i)
                {
                    wchar_t pair[3] = { hex[i * 2], hex[i * 2 + 1], L'\0' };
                    wchar_t* end = nullptr;
                    const long byte = std::wcstol(pair, &end, 16);
                    if (end != pair + 2)
                    {
                        valid = false;
                        break;
                    }
                    restored.raw[i] = static_cast<uint8_t>(byte);
                }
                restored.raw_valid = valid;
            }
        }
    }
    std::fclose(file);
    state.config = restored;
    device_settings_fill_dialog(dlg, restored);
    device_settings_set_status(dlg, L"Backup loaded into the fields. Review and press Apply to write it to the device.");
}

LRESULT CALLBACK device_settings_window_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        DeviceDialogState* state = new DeviceDialogState();
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        const int margin = DP(12);
        const int group_w = DP(576);
        create_settings_control(hwnd, L"STATIC", L"", SS_NOPREFIX, 0, IDC_DEV_SERIAL,
                                margin, DP(10), group_w, DP(18));
        create_settings_control(hwnd, L"STATIC", L"", SS_NOPREFIX, 0, IDC_DEV_FREQ_STATUS,
                                margin, DP(30), group_w, DP(18));
        create_settings_control(hwnd, L"BUTTON", L"Output", BS_GROUPBOX, 0, 0,
                                margin, DP(52), group_w, DP(118));
        create_settings_control(hwnd, L"STATIC", L"Output frequency (Hz)", SS_NOPREFIX, 0, 0,
                                DP(24), DP(74), DP(130), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_OUTPUT_EDIT,
                                DP(158), DP(74), DP(100), DP(22));
        create_settings_control(hwnd, L"BUTTON", L"Set frequency", BS_PUSHBUTTON, 0, IDC_DEV_SET_FREQ_BUTTON,
                                DP(266), DP(74), DP(100), DP(22));
        create_settings_control(hwnd, L"STATIC", L"", SS_NOPREFIX, 0, IDC_DEV_SOLVED_LABEL,
                                DP(158), DP(100), DP(420), DP(16));
        create_settings_control(hwnd, L"STATIC", L"GPS reference (Hz)", SS_NOPREFIX, 0, 0,
                                DP(24), DP(122), DP(130), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_FIN_EDIT,
                                DP(158), DP(122), DP(100), DP(22));
        create_settings_control(hwnd, L"BUTTON", L"Enable output", BS_AUTOCHECKBOX, 0, IDC_DEV_OUTPUT_CHECK,
                                DP(24), DP(148), DP(110), DP(20));
        create_settings_control(hwnd, L"STATIC", L"Drive strength", SS_NOPREFIX, 0, 0,
                                DP(200), DP(150), DP(80), DP(18));
        create_settings_control(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 0, IDC_DEV_DRIVE_COMBO,
                                DP(284), DP(146), DP(80), DP(200));
        create_settings_control(hwnd, L"BUTTON", L"Blink LED", BS_PUSHBUTTON, 0, IDC_DEV_BLINK_BUTTON,
                                DP(396), DP(146), DP(84), DP(22));
        create_settings_control(hwnd, L"BUTTON", L"Advanced PLL", BS_GROUPBOX, 0, 0,
                                margin, DP(176), group_w, DP(92));
        create_settings_control(hwnd, L"STATIC", L"N3", SS_NOPREFIX, 0, 0,
                                DP(24), DP(198), DP(26), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_N3_EDIT,
                                DP(52), DP(198), DP(52), DP(22));
        create_settings_control(hwnd, L"STATIC", L"N2_HS", SS_NOPREFIX, 0, 0,
                                DP(116), DP(198), DP(40), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_N2HS_EDIT,
                                DP(158), DP(198), DP(52), DP(22));
        create_settings_control(hwnd, L"STATIC", L"N2_LS", SS_NOPREFIX, 0, 0,
                                DP(222), DP(198), DP(40), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_N2LS_EDIT,
                                DP(264), DP(198), DP(64), DP(22));
        create_settings_control(hwnd, L"STATIC", L"Bandwidth", SS_NOPREFIX, 0, 0,
                                DP(340), DP(198), DP(60), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_BW_EDIT,
                                DP(402), DP(198), DP(44), DP(22));
        create_settings_control(hwnd, L"STATIC", L"Skew", SS_NOPREFIX, 0, 0,
                                DP(458), DP(198), DP(30), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_SKEW_EDIT,
                                DP(490), DP(198), DP(44), DP(22));
        create_settings_control(hwnd, L"STATIC", L"N1_HS", SS_NOPREFIX, 0, 0,
                                DP(24), DP(228), DP(40), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_N1HS_EDIT,
                                DP(66), DP(228), DP(52), DP(22));
        create_settings_control(hwnd, L"STATIC", L"NC1_LS", SS_NOPREFIX, 0, 0,
                                DP(130), DP(228), DP(48), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_NC1LS_EDIT,
                                DP(180), DP(228), DP(52), DP(22));
        create_settings_control(hwnd, L"STATIC", L"NC2_LS", SS_NOPREFIX, 0, 0,
                                DP(244), DP(228), DP(48), DP(18));
        create_settings_control(hwnd, L"EDIT", L"", 0, 0, IDC_DEV_NC2LS_EDIT,
                                DP(294), DP(228), DP(52), DP(22));
        create_settings_control(hwnd, L"BUTTON", L"Timecode (LTC)", BS_GROUPBOX, 0, 0,
                                margin, DP(274), group_w, DP(88));
        create_settings_control(hwnd, L"BUTTON", L"Enable timecode", BS_AUTOCHECKBOX, 0, IDC_DEV_TC_CHECK,
                                DP(24), DP(296), DP(120), DP(20));
        create_settings_control(hwnd, L"STATIC", L"Frame rate", SS_NOPREFIX, 0, 0,
                                DP(200), DP(298), DP(64), DP(18));
        create_settings_control(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST, 0, IDC_DEV_TC_FRAMERATE_COMBO,
                                DP(266), DP(294), DP(84), DP(200));
        create_settings_control(hwnd, L"STATIC", L"Time zone", SS_NOPREFIX, 0, 0,
                                DP(366), DP(298), DP(60), DP(18));
        create_settings_control(hwnd, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, 0, IDC_DEV_TC_TIMEZONE_COMBO,
                                DP(428), DP(294), DP(100), DP(300));
        create_settings_control(hwnd, L"STATIC", L"", SS_NOPREFIX, 0, IDC_DEV_TC_NOTE,
                                DP(24), DP(324), DP(552), DP(30));
        create_settings_control(hwnd, L"BUTTON", L"Save backup...", BS_PUSHBUTTON, 0, IDC_DEV_SAVE_BACKUP,
                                margin, DP(370), DP(104), DP(24));
        create_settings_control(hwnd, L"BUTTON", L"Restore backup...", BS_PUSHBUTTON, 0, IDC_DEV_RESTORE_BACKUP,
                                DP(124), DP(370), DP(112), DP(24));
        create_settings_control(hwnd, L"BUTTON", L"Apply", BS_PUSHBUTTON | BS_DEFPUSHBUTTON, 0, IDC_DEV_APPLY,
                                DP(404), DP(370), DP(84), DP(24));
        create_settings_control(hwnd, L"BUTTON", L"Cancel", BS_PUSHBUTTON, 0, IDC_DEV_CANCEL,
                                DP(496), DP(370), DP(84), DP(24));
        create_settings_control(hwnd, L"STATIC", L"", SS_NOPREFIX, 0, IDC_DEV_STATUS,
                                margin, DP(402), group_w, DP(34));
        // Combo contents.
        const HWND drive_combo = GetDlgItem(hwnd, IDC_DEV_DRIVE_COMBO);
        if (drive_combo != nullptr)
        {
            SendMessageW(drive_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"8 mA"));
            SendMessageW(drive_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"16 mA"));
            SendMessageW(drive_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"24 mA"));
            SendMessageW(drive_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"32 mA"));
        }
        const HWND framerate_combo = GetDlgItem(hwnd, IDC_DEV_TC_FRAMERATE_COMBO);
        if (framerate_combo != nullptr)
        {
            SendMessageW(framerate_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"24 FPS"));
            SendMessageW(framerate_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"25 FPS"));
            SendMessageW(framerate_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"30 FPS"));
        }
        device_settings_fill_timezone_combo(GetDlgItem(hwnd, IDC_DEV_TC_TIMEZONE_COMBO));
        // Timecode is read-only until the device write command is identified.
        EnableWindow(GetDlgItem(hwnd, IDC_DEV_TC_CHECK), FALSE);
        EnableWindow(GetDlgItem(hwnd, IDC_DEV_TC_FRAMERATE_COMBO), FALSE);
        EnableWindow(GetDlgItem(hwnd, IDC_DEV_TC_TIMEZONE_COMBO), FALSE);
        SetDlgItemTextW(hwnd, IDC_DEV_TC_NOTE,
                        L"Timecode values are read from the device. Writing timecode settings is not implemented yet.");
        // Every editable device setting explains its effect when hovered or clicked.
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_OUTPUT_EDIT),
            L"Requested GPSDO output frequency in hertz. Set frequency solves the PLL dividers; Apply writes the configuration to the device.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_FIN_EDIT),
            L"GPSDO reference or input frequency in hertz (10 kHz..16 MHz). Must match the hardware; the PLL solver uses it to reach the output frequency.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_SET_FREQ_BUTTON),
            L"Solve the PLL divider chain for the target output and reference frequencies. Press Apply to write it to the GPSDO.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_OUTPUT_CHECK),
            L"Turn the GPSDO output on or off. Apply writes the setting and verifies it by readback.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_DRIVE_COMBO),
            L"Output drive strength in milliamps (8, 16, 24, or 32). Higher values drive heavier loads; Apply writes and verifies it.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_BLINK_BUTTON),
            L"Blink the GPSDO LED to identify the connected device. Press again to stop.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_SAVE_BACKUP),
            L"Save the device configuration to a plain-text backup file for later restore.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_RESTORE_BACKUP),
            L"Load a saved device backup into the fields for review. Press Apply to write it to the GPSDO.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_N3_EDIT),
            L"PLL divider N3. Set frequency fills it automatically; manual edits are for advanced use. Apply writes and verifies it.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_N2HS_EDIT),
            L"PLL high-speed feedback divider N2_HS. Set frequency calculates it; Apply writes and verifies the value.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_N2LS_EDIT),
            L"PLL low-speed feedback divider N2_LS. Set frequency calculates it; Apply writes and verifies the value.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_N1HS_EDIT),
            L"PLL high-speed output divider N1_HS. Set frequency calculates it; Apply writes and verifies the value.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_NC1LS_EDIT),
            L"PLL low-speed output divider NC1_LS. Set frequency calculates it; Apply writes and verifies the value.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_NC2LS_EDIT),
            L"PLL low-speed output divider NC2_LS. Set frequency calculates it; Apply writes and verifies the value.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_BW_EDIT),
            L"PLL loop-bandwidth code. Lower values filter the reference more heavily; higher values track faster. Apply writes and verifies it.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_SKEW_EDIT),
            L"PLL skew trim, -128..127. Fine-tunes the output timing; Apply writes and verifies it.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_TC_CHECK),
            L"Enable the timecode output. Read-only in this build because the device timecode write command is not implemented.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_TC_FRAMERATE_COMBO),
            L"Timecode frame rate (24, 25, or 30 FPS). Read-only in this build because timecode writing is not implemented.");
        add_settings_tooltip_with_label(hwnd, GetDlgItem(hwnd, IDC_DEV_TC_TIMEZONE_COMBO),
            L"Timecode time zone offset, UTC-11:45 through UTC+12:00. Read-only in this build because timecode writing is not implemented.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_APPLY),
            L"Write the edited configuration to the GPSDO and verify it by reading it back. Timecode settings remain read-only.");
        add_settings_tooltip(hwnd, GetDlgItem(hwnd, IDC_DEV_CANCEL),
            L"Close without writing changes to the device.");
        // Load the current device configuration.
        wchar_t error[256] = {};
        if (gpsdo_read_device_config(state->config, error, sizeof(error) / sizeof(error[0])))
        {
            state->loaded = true;
            device_settings_fill_dialog(hwnd, state->config);
            device_settings_set_status(hwnd, L"Device configuration loaded.");
        }
        else
        {
            device_settings_copy_text(state->load_error, 256, error);
            device_settings_set_status(hwnd, error);
            for (int id : { IDC_DEV_OUTPUT_EDIT, IDC_DEV_SET_FREQ_BUTTON, IDC_DEV_FIN_EDIT,
                            IDC_DEV_OUTPUT_CHECK, IDC_DEV_DRIVE_COMBO, IDC_DEV_BLINK_BUTTON,
                            IDC_DEV_N3_EDIT, IDC_DEV_N2HS_EDIT, IDC_DEV_N2LS_EDIT,
                            IDC_DEV_N1HS_EDIT, IDC_DEV_NC1LS_EDIT, IDC_DEV_NC2LS_EDIT,
                            IDC_DEV_BW_EDIT, IDC_DEV_SKEW_EDIT, IDC_DEV_SAVE_BACKUP,
                            IDC_DEV_RESTORE_BACKUP, IDC_DEV_APPLY })
                EnableWindow(GetDlgItem(hwnd, id), FALSE);
        }
        return 0;
    }
    case WM_COMMAND:
    {
        DeviceDialogState* state =
            reinterpret_cast<DeviceDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (state == nullptr)
            return 0;
        const int id = LOWORD(wParam);
        if (id == IDC_DEV_CANCEL || id == IDCANCEL)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        if (!state->loaded)
            return 0;
        if (id == IDC_DEV_SET_FREQ_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            uint32_t fin = 0;
            uint32_t target = 0;
            if (!device_settings_read_uint(hwnd, IDC_DEV_FIN_EDIT, fin) ||
                !device_settings_read_uint(hwnd, IDC_DEV_OUTPUT_EDIT, target))
            {
                SetDlgItemTextW(hwnd, IDC_DEV_SOLVED_LABEL,
                                L"Enter valid GPS reference and target frequencies.");
                return 0;
            }
            const GpsDoPllSolution solution = gpsdo_solve_pll(fin, target);
            wchar_t label[256] = {};
            if (!solution.found)
            {
                std::swprintf(label, 256,
                              L"No exact divider solution for %u Hz at this reference frequency.",
                              target);
            }
            else
            {
                SetDlgItemInt(hwnd, IDC_DEV_N3_EDIT, solution.n3, FALSE);
                SetDlgItemInt(hwnd, IDC_DEV_N2HS_EDIT, solution.n2_hs, FALSE);
                SetDlgItemInt(hwnd, IDC_DEV_N2LS_EDIT, solution.n2_ls, FALSE);
                SetDlgItemInt(hwnd, IDC_DEV_N1HS_EDIT, solution.n1_hs, FALSE);
                SetDlgItemInt(hwnd, IDC_DEV_NC1LS_EDIT, solution.nc1_ls, FALSE);
                SetDlgItemInt(hwnd, IDC_DEV_NC2LS_EDIT, solution.nc2_ls, FALSE);
                std::swprintf(label, 256,
                              L"Achieves exactly %u Hz (oscillator %llu Hz). Press Apply to write.",
                              solution.achieved_hz,
                              static_cast<unsigned long long>(solution.fosc_hz));
            }
            SetDlgItemTextW(hwnd, IDC_DEV_SOLVED_LABEL, label);
            return 0;
        }
        if (id == IDC_DEV_BLINK_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            state->blink_on = !state->blink_on;
            if (gpsdo_blink_device_led(state->blink_on))
                device_settings_set_status(hwnd, state->blink_on
                    ? L"Blink command sent; the LED should flash. Press again to stop."
                    : L"Blink stopped.");
            else
            {
                state->blink_on = !state->blink_on;
                device_settings_set_status(hwnd, L"The GPSDO did not accept the blink command.");
            }
            return 0;
        }
        if (id == IDC_DEV_SAVE_BACKUP && HIWORD(wParam) == BN_CLICKED)
        {
            device_settings_save_backup(hwnd, *state);
            return 0;
        }
        if (id == IDC_DEV_RESTORE_BACKUP && HIWORD(wParam) == BN_CLICKED)
        {
            device_settings_restore_backup(hwnd, *state);
            return 0;
        }
        if (id == IDC_DEV_APPLY && HIWORD(wParam) == BN_CLICKED)
        {
            device_settings_apply_from_dialog(hwnd, *state);
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
    {
        remove_settings_tooltips(hwnd);
        DeviceDialogState* state =
            reinterpret_cast<DeviceDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        delete state;
        if (g_device_settings_hwnd == hwnd)
            g_device_settings_hwnd = nullptr;
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }
}

void show_device_settings_dialog(HWND owner)
{
    if (g_device_settings_hwnd != nullptr && IsWindow(g_device_settings_hwnd))
    {
        ShowWindow(g_device_settings_hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(g_device_settings_hwnd);
        return;
    }
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = device_settings_window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszClassName = L"NtpClientDeviceSettings";
    if (!RegisterClassExW(&window_class) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return;
    const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
    RECT rect{0, 0, DP(600), DP(444)};
    AdjustWindowRectEx(&rect, style, FALSE, WS_EX_DLGMODALFRAME);
    const int window_width = rect.right - rect.left;
    const int window_height = rect.bottom - rect.top;
    RECT owner_rect{};
    GetWindowRect(owner, &owner_rect);
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    int x = owner_rect.left + ((owner_rect.right - owner_rect.left) - window_width) / 2;
    int y = owner_rect.top + ((owner_rect.bottom - owner_rect.top) - window_height) / 2;
    if (x < work_area.left) x = work_area.left;
    if (y < work_area.top) y = work_area.top;
    if (x + window_width > work_area.right) x = work_area.right - window_width;
    if (y + window_height > work_area.bottom) y = work_area.bottom - window_height;
    g_device_settings_hwnd = CreateWindowExW(WS_EX_DLGMODALFRAME, L"NtpClientDeviceSettings",
                                             L"GPSDO Device Settings", style, x, y,
                                             window_width, window_height, owner, nullptr, instance, nullptr);
    if (g_device_settings_hwnd == nullptr)
        return;
    EnableWindow(owner, FALSE);
    ShowWindow(g_device_settings_hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(g_device_settings_hwnd);
    MSG msg{};
    while (g_device_settings_hwnd != nullptr && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        if ((msg.hwnd == g_device_settings_hwnd || IsChild(g_device_settings_hwnd, msg.hwnd)) &&
            IsDialogMessageW(g_device_settings_hwnd, &msg))
            continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    EnableWindow(owner, TRUE);
    SetForegroundWindow(owner);
}

#endif

#if NTP_LEO_ENABLED
const wchar_t* kUsageText =
    L"Usage: NtpClient-LeoExperimental.exe [options]\n\n"
    L"  --server <host>    NTP server name or address, repeatable up to 5 (first is primary)\n"
    L"  --interval <ms>    Primary query period, 50 to 86400000 (default 2000)\n"
    L"  --nosync           Start with automatic clock setting disabled\n"
    L"  --sync             Start with automatic clock setting enabled\n"
    L"  --autostart        Begin querying immediately\n"
    L"  --help             Show this help\n\n"
    L"Experimental Leo Bodnar Mini GPSDO support (shown only when a Mini is connected):\n"
    L"The GPSDO panel reads a connected Leo Bodnar Mini GPS over USB HID.\n"
    L"Tick 'Use GPSDO time pulse' together with 'Auto-sync clock' to sync\n"
    L"the UTC clock from its UBX time pulses instead of from NTP. Leave the\n"
    L"NTP server blank for a GPSDO-only run, or fill it in for comparison\n"
    L"charts. Use 'GPS stats & charts' for satellite, accuracy, clock and\n"
    L"NTP-vs-GPSDO history. Smooth rate steering is the GPSDO default; switch\n"
    L"to direct steps or tune it in that window's 'Sync settings...' dialog.\n\n"
    L"The Mini's v1.20+ USB CDC port is read by 'NMEA stats...' for read-only\n"
    L"NMEA 0183 monitoring; it never steers the clock or pulse calibration.\n\n"
    L"Clock syncing from an unelevated process is denied by Windows.\n"
    L"Without elevation the client still monitors the server normally.";
#else
const wchar_t* kUsageText =
    L"Usage: NtpClient.exe [options]\n\n"
    L"  --server <host>    NTP server name or address, repeatable up to 5 (first is primary)\n"
    L"  --interval <ms>    Primary query period, 50 to 86400000 (default 2000)\n"
    L"  --nosync           Start with automatic clock setting disabled\n"
    L"  --sync             Start with automatic clock setting enabled\n"
    L"  --autostart        Begin querying immediately\n"
    L"  --help             Show this help\n\n"
    L"Clock syncing from an unelevated process is denied by Windows.\n"
    L"Without elevation the client still monitors the server normally.";
#endif

bool parse_options(StartupOptions& options, bool& show_help)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr)
        return false;
    bool ok = true;
    bool server_specified = false;
    for (int i = 1; i < argc && ok; ++i)
    {
        if (std::wcscmp(argv[i], L"--help") == 0 || std::wcscmp(argv[i], L"-h") == 0)
        {
            show_help = true;
        }
        else if (std::wcscmp(argv[i], L"--nosync") == 0)
        {
            options.sync = false;
        }
        else if (std::wcscmp(argv[i], L"--sync") == 0)
        {
            options.sync = true;
        }
        else if (std::wcscmp(argv[i], L"--autostart") == 0)
        {
            options.auto_start = true;
        }
        else if (std::wcscmp(argv[i], L"--server") == 0)
        {
            if (i + 1 >= argc)
                ok = false;
            else
            {
                if (!server_specified)
                {
                    const unsigned kept_primary_interval = options.servers.interval_ms[0];
                    options.servers = NtpServerList{};
                    options.servers.interval_ms[0] = kept_primary_interval;
                    server_specified = true;
                }
                if (!ntp_server_list_add(options.servers, argv[++i]))
                    ok = false;
                else if (options.servers.count > 1)
                    options.servers.interval_ms[options.servers.count - 1] = 60000;
            }
        }
        else if (std::wcscmp(argv[i], L"--interval") == 0)
        {
            if (i + 1 >= argc)
            {
                ok = false;
            }
            else
            {
                wchar_t* end = nullptr;
                errno = 0;
                const unsigned long value = std::wcstoul(argv[++i], &end, 10);
                if (errno != 0 || end == argv[i] || *end != L'\0' ||
                    value < kMinIntervalMs || value > kMaxIntervalMs)
                    ok = false;
                else
                    options.servers.interval_ms[0] = static_cast<unsigned>(value);
            }
        }
        else
        {
            ok = false;
        }
    }
    LocalFree(argv);
    return ok;
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        g_hwnd = hwnd;
        init_controls(hwnd);
        layout_controls(hwnd);
        update_clock_text();
        set_status(L"Disabled", kColorDisabled);
        if (!g_options.sync)
            set_detail(L"Monitoring only. Enable Auto-sync clock and run elevated to set Windows UTC.");
        else
            set_detail(L"Ready. Clock syncing is enabled.");
        InitializeCriticalSection(&g_state_cs);
        g_state_cs_ready = true;
        g_wake_event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (g_wake_event == nullptr)
            return -1;
        g_worker_thread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, worker_main, nullptr, 0, nullptr));
        if (g_worker_thread == nullptr)
            return -1;
#if NTP_LEO_ENABLED
        if (!g_gpsdo_monitor.start(gpsdo_monitor_callback, nullptr))
        {
            g_gps_color = kColorError;
            SetWindowTextW(g_gps_title, L"GPSDO: reader thread could not start");
            SetWindowTextW(g_gps_detail, L"USB GPSDO support is unavailable in this process.");
        }
#endif
        SetTimer(hwnd, kClockTimer, 50, nullptr);
        return 0;
    }
    case WM_SIZE:
        if (g_state_cs_ready)
        {
            layout_controls(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_GETMINMAXINFO:
    {
        MINMAXINFO* info = reinterpret_cast<MINMAXINFO*>(lParam);
        const int minimum_height = DP(638) - (leo_panel_visible() ? 0 : DP(66 + 8));
        RECT minimum{0, 0, DP(780), minimum_height};
        AdjustWindowRectEx(&minimum, WS_OVERLAPPEDWINDOW, FALSE,
                           WS_EX_APPWINDOW | WS_EX_CONTROLPARENT);
        if (GetMenu(hwnd) != nullptr)
            minimum.bottom += GetSystemMetrics(SM_CYMENU);
        info->ptMinTrackSize.x = minimum.right - minimum.left;
        info->ptMinTrackSize.y = minimum.bottom - minimum.top;
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        paint_main(hwnd);
        return 0;
    case WM_LBUTTONDOWN:
    {
        const POINT point{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
        if (toggle_legend_at(g_main_legend_hits, g_main_legend_hit_count, point))
            InvalidateRect(hwnd, &g_chart_rect, FALSE);
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT)
        {
            POINT point{};
            GetCursorPos(&point);
            ScreenToClient(hwnd, &point);
            if (legend_contains(g_main_legend_hits, g_main_legend_hit_count, point))
            {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    case WM_CTLCOLORSTATIC:
    {
        HDC dc = reinterpret_cast<HDC>(wParam);
        HWND control = reinterpret_cast<HWND>(lParam);
        SetBkMode(dc, TRANSPARENT);
        if (control == g_status_value)
            SetTextColor(dc, g_status_color);
#if NTP_LEO_ENABLED
        else if (control == g_gps_title)
            SetTextColor(dc, g_gps_color);
        else if (control == g_detail || control == g_gps_detail)
#else
        else if (control == g_detail)
#endif
            SetTextColor(dc, kColorMuted);
        else
            SetTextColor(dc, kColorText);
        if (is_white_control(control))
        {
            SetBkColor(dc, kColorPanel);
            return reinterpret_cast<LRESULT>(g_white_brush);
        }
        SetBkColor(dc, kColorBackground);
        return reinterpret_cast<LRESULT>(g_bg_brush);
    }
    case WM_TIMER:
        if (wParam == kClockTimer)
            update_clock_text();
        update_settings_tooltips();
        return 0;
    case WM_COMMAND:
        if (LOWORD(wParam) == IDM_NTP_SERVERS)
        {
            show_ntp_servers_dialog(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDM_SYNC_SETTINGS)
        {
            show_sync_settings_dialog(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDM_NTP_FILTERS)
        {
            show_ntp_filters_dialog(hwnd);
            return 0;
        }
#if NTP_LEO_ENABLED
        if (LOWORD(wParam) == IDM_DEVICE_SETTINGS)
        {
            show_device_settings_dialog(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDC_GPS_DETAILS_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            show_gps_details_window(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDC_NMEA_DETAILS_BUTTON && HIWORD(wParam) == BN_CLICKED)
        {
            show_nmea_stats_window(hwnd);
            return 0;
        }
#endif
        if (LOWORD(wParam) == IDC_SYNC_CHECK && HIWORD(wParam) == BN_CLICKED)
        {
            save_general_settings_from_controls();
            return 0;
        }
#if NTP_LEO_ENABLED
        if (LOWORD(wParam) == IDC_GPS_SYNC_CHECK && HIWORD(wParam) == BN_CLICKED)
        {
            g_remembered_gpsdo_sync = SendMessageW(g_gps_sync_check, BM_GETCHECK, 0, 0) == BST_CHECKED;
            save_general_settings_from_controls();
            return 0;
        }
#endif
        if ((LOWORD(wParam) == IDC_SERVER_EDIT || LOWORD(wParam) == IDC_INTERVAL_EDIT) &&
            HIWORD(wParam) == EN_KILLFOCUS)
        {
            save_general_settings_from_controls();
            return 0;
        }
        if (LOWORD(wParam) == IDC_START_STOP && HIWORD(wParam) == BN_CLICKED)
        {
            toggle_running(hwnd);
            return 0;
        }
        if (LOWORD(wParam) == IDOK)
        {
            toggle_running(hwnd);
            return 0;
        }
        return 0;
    case DM_GETDEFID:
        return MAKELRESULT(IDC_START_STOP, DC_HASDEFID);
    case WM_APP_RESULT:
    {
        ResultMessage* result = reinterpret_cast<ResultMessage*>(lParam);
        if (result != nullptr)
        {
            handle_result(hwnd, result);
            delete result;
        }
        return 0;
    }
#if NTP_LEO_ENABLED
    case WM_APP_GPSDO:
    {
        GpsDoUiMessage* gpsdo_message = reinterpret_cast<GpsDoUiMessage*>(lParam);
        if (gpsdo_message != nullptr)
        {
            handle_gpsdo_message(hwnd, gpsdo_message);
            delete gpsdo_message;
        }
        return 0;
    }
    case WM_APP_NMEA:
    {
        NmeaUiMessage* nmea_message = reinterpret_cast<NmeaUiMessage*>(lParam);
        if (nmea_message != nullptr)
        {
            handle_nmea_message(hwnd, nmea_message);
            delete nmea_message;
        }
        return 0;
    }
#endif
    case WM_APP_AUTOSTART:
        toggle_running(hwnd);
        return 0;
    case WM_CLOSE:
        save_general_settings_from_controls();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
    {
        KillTimer(hwnd, kClockTimer);
        remove_settings_tooltips(hwnd);
        destroy_settings_tooltip_window();
        g_shutdown.store(true, std::memory_order_release);
#if NTP_LEO_ENABLED
        g_gpsdo_clock_sync.store(false, std::memory_order_release);
        clock_rate_restore_and_reset();
        g_gpsdo_sync_generation.fetch_add(1, std::memory_order_acq_rel);
        g_gpsdo_monitor.stop();
        g_nmea_monitor.stop();
#endif
        if (g_state_cs_ready)
        {
            EnterCriticalSection(&g_state_cs);
            g_run_requested = false;
            g_generation.fetch_add(1, std::memory_order_acq_rel);
            LeaveCriticalSection(&g_state_cs);
        }
        if (g_wake_event != nullptr)
            SetEvent(g_wake_event);
        bool worker_stopped = true;
        if (g_worker_thread != nullptr)
        {
            worker_stopped = WaitForSingleObject(g_worker_thread, 5000) == WAIT_OBJECT_0;
            CloseHandle(g_worker_thread);
            g_worker_thread = nullptr;
        }
        if (worker_stopped)
        {
            MSG pending{};
            while (PeekMessageW(&pending, hwnd, WM_APP_RESULT, WM_APP_RESULT, PM_REMOVE))
            {
                if (pending.lParam != 0)
                    delete reinterpret_cast<ResultMessage*>(pending.lParam);
            }
            if (g_state_cs_ready)
            {
                g_state_cs_ready = false;
                DeleteCriticalSection(&g_state_cs);
            }
            if (g_wake_event != nullptr)
            {
                CloseHandle(g_wake_event);
                g_wake_event = nullptr;
            }
        }
#if NTP_LEO_ENABLED
        MSG pending_gpsdo{};
        while (PeekMessageW(&pending_gpsdo, hwnd, WM_APP_GPSDO, WM_APP_GPSDO, PM_REMOVE))
        {
            if (pending_gpsdo.lParam != 0)
                delete reinterpret_cast<GpsDoUiMessage*>(pending_gpsdo.lParam);
        }
        MSG pending_nmea{};
        while (PeekMessageW(&pending_nmea, hwnd, WM_APP_NMEA, WM_APP_NMEA, PM_REMOVE))
        {
            if (pending_nmea.lParam != 0)
                delete reinterpret_cast<NmeaUiMessage*>(pending_nmea.lParam);
        }
#endif
        destroy_resources();
        if (HMENU menu = GetMenu(hwnd))
        {
            SetMenu(hwnd, nullptr);
            DestroyMenu(menu);
        }
        PostQuitMessage(0);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace

HMENU create_main_menu()
{
    HMENU menu = CreateMenu();
    if (menu == nullptr)
        return nullptr;
    HMENU settings = CreatePopupMenu();
    if (settings == nullptr)
    {
        DestroyMenu(menu);
        return nullptr;
    }
    AppendMenuW(settings, MF_STRING, IDM_NTP_SERVERS, L"&NTP servers...");
    AppendMenuW(settings, MF_STRING, IDM_SYNC_SETTINGS, L"&Sync settings...");
    AppendMenuW(settings, MF_STRING, IDM_NTP_FILTERS, L"NTP &filters...");
    // The experimental Leo Bodnar item is added by update_leo_menu_item() only
    // while a Mini is connected.
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(settings), L"&Settings");
    return menu;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_command)
{
    SetProcessDPIAware();
    INITCOMMONCONTROLSEX common{};
    common.dwSize = sizeof(common);
    common.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&common);

    HDC screen_dc = GetDC(nullptr);
    if (screen_dc != nullptr)
    {
        const int dpi = GetDeviceCaps(screen_dc, LOGPIXELSX);
        if (dpi > 0)
            g_dpi = dpi;
        ReleaseDC(nullptr, screen_dc);
    }

    g_options.sync = ntp_is_elevated();
    load_saved_settings();
    if (g_config_storage_failed)
    {
        MessageBoxW(nullptr,
                    g_config_migration_failed
                        ? L"The existing gpsdo-calibration.ini could not be copied to %APPDATA%\\NtpClient. The old file was left intact; settings will not be saved during this session."
                        : L"The settings directory (%APPDATA%\\NtpClient or NTPCLIENT_CONFIG_DIR) is unavailable. Settings will not be loaded or saved during this session.",
                    L"NTP Client", MB_OK | MB_ICONWARNING);
    }
    const NtpServerList saved_before_cli = g_options.servers;
    bool show_help = false;
    if (!parse_options(g_options, show_help))
    {
        MessageBoxW(nullptr,
                    L"Invalid command-line option. Use --help for usage.",
                    L"NTP Client", MB_OK | MB_ICONERROR);
        return 2;
    }
    if (show_help)
    {
        MessageBoxW(nullptr, kUsageText, L"NTP Client", MB_OK | MB_ICONINFORMATION);
        return 0;
    }
    g_server_list = g_options.servers;
    g_cli_override_server_settings = !ntp_server_list_equal(saved_before_cli, g_options.servers);

    make_fonts();
    const DWORD style = WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN;
    const DWORD ex_style = WS_EX_APPWINDOW | WS_EX_CONTROLPARENT;
    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (window_class.hIcon == nullptr)
        window_class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    window_class.hIconSm = window_class.hIcon;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.lpszClassName = L"NtpClientLeanWindow";
    if (!RegisterClassExW(&window_class))
        return 1;

    HMENU main_menu = create_main_menu();
    if (main_menu == nullptr)
        return 1;
    RECT window_rect{0, 0, DP(800), DP(668)};
    AdjustWindowRectEx(&window_rect, style, FALSE, ex_style);
    window_rect.bottom += GetSystemMetrics(SM_CYMENU);
    const int window_width = window_rect.right - window_rect.left;
    const int window_height = window_rect.bottom - window_rect.top;
    RECT work_area{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
    const int window_x = work_area.left + ((work_area.right - work_area.left) - window_width) / 2;
    const int window_y = work_area.top + ((work_area.bottom - work_area.top) - window_height) / 2;

#if NTP_LEO_ENABLED
    const wchar_t* window_title = L"NTP Client - Lean Win32 (Leo Experimental)";
#else
    const wchar_t* window_title = L"NTP Client - Lean Win32";
#endif
    HWND hwnd = CreateWindowExW(ex_style, window_class.lpszClassName, window_title,
                               style, window_x, window_y, window_width, window_height,
                               nullptr, main_menu, instance, nullptr);
    if (hwnd == nullptr)
    {
        DestroyMenu(main_menu);
        return 1;
    }
    ShowWindow(hwnd, show_command);
    UpdateWindow(hwnd);
    if (g_options.auto_start)
        PostMessageW(hwnd, WM_APP_AUTOSTART, 0, 0);

    MSG message{};
    BOOL result = 0;
    while ((result = GetMessageW(&message, nullptr, 0, 0)) > 0)
    {
        if (IsDialogMessageW(hwnd, &message))
            continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
