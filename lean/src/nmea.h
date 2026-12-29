#pragma once

// NMEA 0183 statistics path for the Leo Bodnar Mini's USB CDC interface
// (firmware v1.20 and later). This is a monitor/comparison feed only: it never
// changes the clock. The sentence parser and framing buffer are pure and are
// covered by the offline test program.

#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <mutex>

enum : unsigned
{
    NMEA_EVENT_CONNECTED    = 1u << 0,
    NMEA_EVENT_DISCONNECTED = 1u << 1,
    NMEA_EVENT_SENTENCE     = 1u << 2,
    NMEA_EVENT_STATUS       = 1u << 3,
};

// NMEA 0183 limits a sentence, including '$', checksum and CR/LF, to 82
// characters. The receive buffer has one extra byte for a terminator.
constexpr size_t NMEA_MAX_SENTENCE_LENGTH = 82;
constexpr int NMEA_KIND_COUNT = 8;
constexpr int NMEA_RECEIPT_WINDOW = 15;
constexpr uint64_t NMEA_STALE_AFTER_MS = 3000;

// Per-epoch telemetry history. 3600 epochs cover one hour at 1 Hz.
constexpr int NMEA_HISTORY_CAPACITY = 3600;
constexpr int NMEA_HISTORY_MAX_SATELLITES = 64;
constexpr int NMEA_GSA_MAX_SV = 12;
constexpr int NMEA_GSV_MAX_SATELLITES = 4;

// GSV/GSA/VTG sentences carry no UTC time of their own. An epoch is sealed a
// short delay after its matched RMC+GGA second so sentences that complete the
// same second still join that epoch instead of the next one.
constexpr uint64_t NMEA_EPOCH_SEAL_DELAY_MS = 1200;

enum class NmeaKind : unsigned
{
    Other = 0,
    RMC,
    GGA,
    ZDA,
    GLL,
    VTG,
    GSA,
    GSV,
    Count
};

struct NmeaTime
{
    bool valid = false;
    unsigned hour = 0;
    unsigned minute = 0;
    unsigned second = 0;
    int64_t nanosecond = 0;
    int64_t ns_of_day = 0;
};

struct NmeaDate
{
    bool valid = false;
    unsigned year = 0;
    unsigned month = 0;
    unsigned day = 0;
};

struct NmeaDecoded
{
    char talker[3] = {};
    char formatter[4] = {};
    NmeaKind kind = NmeaKind::Other;

    NmeaTime time;
    NmeaDate date;
    bool data_valid = false;
    int64_t utc_unix_ns = 0;

    char rmc_status = 0;      // A = active, V = void
    char rmc_mode = 0;        // optional NMEA 2.3+ mode indicator
    char rmc_nav_status = 0;  // optional NMEA 4.10+ navigational status

    unsigned gga_quality = 0;
    unsigned gga_satellites = 0;
    bool has_hdop = false;
    double hdop = 0.0;
    bool has_position = false;
    double latitude_deg = 0.0;
    double longitude_deg = 0.0;
    bool has_altitude = false;
    double altitude_m = 0.0;
    bool has_geoid_separation = false;
    double geoid_separation_m = 0.0;

    // GLL is decoded for completeness; RMC+GGA remain the only epoch gate.
    char gll_status = 0;

    // VTG ground velocity.
    bool has_speed_knots = false;
    double speed_knots = 0.0;
    bool has_course_true = false;
    double course_true_deg = 0.0;

    // GSA fix geometry.
    unsigned gsa_fix_mode = 0;   // 1 = no fix, 2 = 2D, 3 = 3D
    bool has_gsa_pdop = false;
    double gsa_pdop = 0.0;
    bool has_gsa_hdop = false;
    double gsa_hdop = 0.0;
    bool has_gsa_vdop = false;
    double gsa_vdop = 0.0;
    unsigned gsa_sv_count = 0;
    unsigned gsa_sv_prns[NMEA_GSA_MAX_SV] = {};

    // One GSV sentence: up to four satellites of one constellation.
    unsigned gsv_message_count = 0;
    unsigned gsv_message_index = 0;
    unsigned gsv_satellites_in_view = 0;
    unsigned gsv_satellite_count = 0;
    struct GsvSatellite
    {
        unsigned prn = 0;
        bool has_elevation = false;
        double elevation_deg = 0.0;
        bool has_azimuth = false;
        double azimuth_deg = 0.0;
        bool has_snr = false;
        double snr_dbhz = 0.0;
    };
    GsvSatellite gsv_satellites[NMEA_GSV_MAX_SATELLITES] = {};
};

// One satellite sample stored in the telemetry history. Unknown elevation,
// azimuth or SNR stay negative; talker is a two-letter GNSS ID ("GP", ...).
struct NmeaSatelliteSample
{
    char talker[3] = {};
    unsigned prn = 0;
    float elevation_deg = -1.0f;
    float azimuth_deg = -1.0f;
    float snr_dbhz = -1.0f;
    bool used_in_fix = false;
};

// One sealed GNSS epoch: the matched RMC+GGA second plus whatever GSA/GSV/VTG
// data the receiver supplied for that second. Produced only by the monitor
// thread and only for display; it never feeds any clock path.
struct NmeaEpoch
{
    int64_t rmc_utc_unix_ns = 0;          // 0 = unknown
    uint64_t received_tick = 0;           // GetTickCount64 at seal time
    bool has_offset = false;
    double serial_arrival_offset_ms = 0.0;
    bool has_position = false;
    double latitude_deg = 0.0;
    double longitude_deg = 0.0;
    bool has_altitude = false;
    double altitude_msl_m = 0.0;
    bool has_geoid_separation = false;
    double geoid_sep_m = 0.0;
    unsigned fix_quality = 0;
    unsigned sats_used = 0;
    bool has_hdop = false;
    double hdop = 0.0;
    bool has_speed = false;
    double speed_knots = 0.0;
    bool has_course = false;
    double course_deg = 0.0;
    unsigned fix_mode = 0;                // 0 unknown, 1 no fix, 2 = 2D, 3 = 3D
    bool has_pdop = false;
    double pdop = 0.0;
    bool has_vdop = false;
    double vdop = 0.0;
    unsigned sats_in_view = 0;            // latest GSV total for this epoch
    unsigned used_prn_count = 0;
    unsigned used_prns[NMEA_GSA_MAX_SV] = {};
    unsigned satellite_count = 0;
    NmeaSatelliteSample satellites[NMEA_HISTORY_MAX_SATELLITES] = {};
};

// Thread-safe ring buffer of sealed epochs. The monitor thread pushes; the UI
// thread copies snapshots out under the same lock. Every operation is bounded
// and never allocates, so it cannot fail or block for long.
class NmeaTelemetryHistory
{
public:
    NmeaTelemetryHistory() noexcept;
    ~NmeaTelemetryHistory();
    NmeaTelemetryHistory(const NmeaTelemetryHistory&) = delete;
    NmeaTelemetryHistory& operator=(const NmeaTelemetryHistory&) = delete;

    void push(const NmeaEpoch& epoch) noexcept;
    void clear() noexcept;
    int size() const noexcept;
    uint64_t revision() const noexcept;
    // Copies at most "maximum" retained epochs, oldest first, into
    // "destination"; returns the number written.
    int copy_oldest(NmeaEpoch* destination, int maximum) const noexcept;
    // Copies at most "maximum" retained epochs, newest last, into
    // "destination"; returns the number written.
    int copy_newest(NmeaEpoch* destination, int maximum) const noexcept;

private:
    mutable std::mutex mutex_;
    NmeaEpoch* epochs_;
    int head_ = 0;    // next write slot
    int count_ = 0;   // retained epochs (<= NMEA_HISTORY_CAPACITY)
    uint64_t revision_ = 0;
};

// One Windows COM port discovered for the NMEA window's port selector.
struct NmeaComPortInfo
{
    wchar_t name[24] = {};        // "COM4"
    wchar_t label[180] = {};      // friendly name without the "(COMx)" suffix
    bool leo_bodnar = false;      // VID_1DD2&PID_2211 (Leo Bodnar Mini CDC)
};

// Enumerates present COM ports (SetupAPI ports class plus the
// HKLM\HARDWARE\DEVICEMAP\SERIALCOMM fallback), sorted by COM number.
// Returns the number written to "ports" (at most "maximum").
int nmea_enumerate_com_ports(NmeaComPortInfo* ports, int maximum) noexcept;

enum class NmeaParseResult
{
    Ok = 0,
    BadChecksum,
    Malformed,
    IgnoredTalker,
};

// Feed received serial bytes one at a time. Complete returns a pointer to a
// zero-terminated sentence that includes its original *hh<CR><LF>.
enum class NmeaFrameResult
{
    None = 0,
    Complete,
    Malformed,
    TooLong,
};

class NmeaFramer
{
public:
    void reset() noexcept;
    NmeaFrameResult feed(char c, const char*& sentence, size_t& length) noexcept;

private:
    char buffer_[NMEA_MAX_SENTENCE_LENGTH + 1] = {};
    size_t length_ = 0;
    bool active_ = false;
    bool overflow_ = false;
};

// Validate framing, XOR checksum, GNSS talker and the known RMC/GGA/ZDA fields.
// Ok plus decoded.data_valid is the only condition the statistics accumulator
// treats as a usable GNSS fix/time sentence.
NmeaParseResult nmea_parse_sentence(const char* sentence, size_t length,
                                    NmeaDecoded& decoded) noexcept;

const wchar_t* nmea_kind_name(NmeaKind kind) noexcept;
const wchar_t* nmea_talker_name(const char* talker) noexcept;
const wchar_t* nmea_quality_text(unsigned quality) noexcept;
const wchar_t* nmea_mode_text(char mode) noexcept;

struct NmeaState
{
    bool connected = false;
    bool streaming = false;
    wchar_t port_name[24] = {};
    wchar_t message[160] = {};
    uint64_t last_sentence_tick = 0;

    uint64_t accepted_sentences = 0;
    uint64_t checksum_errors = 0;
    uint64_t malformed = 0;
    uint64_t ignored_talkers = 0;
    uint64_t invalid_data = 0;
    uint64_t kind_counts[NMEA_KIND_COUNT] = {};

    // The first usable GNSS talker is selected. Other talkers are counted but
    // never combined with it; a silent talker can be replaced after 3 s.
    char talker[3] = {};
    bool rmc_seen = false;
    bool rmc_valid = false;
    char rmc_status = 0;
    char rmc_mode = 0;
    char rmc_nav_status = 0;
    int64_t rmc_utc_unix_ns = 0;
    uint64_t rmc_received_filetime = 0;
    uint64_t rmc_received_tick = 0;
    double receipt_offset_ms = 0.0;
    double receipt_median_ms = 0.0;
    unsigned receipt_samples = 0;

    bool gga_seen = false;
    bool gga_valid = false;
    unsigned gga_quality = 0;
    unsigned gga_satellites = 0;
    bool has_hdop = false;
    double hdop = 0.0;
    bool has_gga_position = false;
    double latitude_deg = 0.0;
    double longitude_deg = 0.0;
    bool has_gga_altitude = false;
    double altitude_m = 0.0;
    bool has_geoid_separation = false;
    double geoid_separation_m = 0.0;
    int64_t gga_time_of_day_ns = 0;
    uint64_t gga_received_filetime = 0;
    uint64_t gga_received_tick = 0;
    bool gga_matches_rmc = false;

    // Latest GSA/VTG/GSV details for the stats page (informational only;
    // the history ring buffer is the authoritative chart source).
    bool has_gsa = false;
    unsigned gsa_fix_mode = 0;
    bool has_gsa_pdop = false;
    double gsa_pdop = 0.0;
    bool has_gsa_vdop = false;
    double gsa_vdop = 0.0;
    bool has_vtg = false;
    bool has_speed_knots = false;
    double speed_knots = 0.0;
    bool has_course_true = false;
    double course_true_deg = 0.0;
    unsigned sats_in_view = 0;
    uint64_t history_epochs = 0;
};

// Stateful, UI-independent validation of parsed sentences. Keeping this separate
// from Win32 makes the talker, validity and mixed-sentence rules testable.
struct NmeaAccumulator
{
    NmeaState state;

    void reset() noexcept;
    void observe(const NmeaDecoded& decoded, uint64_t received_filetime,
                 uint64_t now_tick) noexcept;
    void note_checksum_error(uint64_t now_tick) noexcept;
    void note_malformed(uint64_t now_tick) noexcept;
    void note_ignored_talker(uint64_t now_tick) noexcept;
    void go_idle() noexcept;
    // Clears RMC/GGA validity when the selected talker stops supplying that
    // sentence for NMEA_STALE_AFTER_MS even if unrelated sentences keep arriving.
    bool expire(uint64_t now_tick) noexcept;
    // Optional sealed-epoch sink. When set, matched RMC+GGA seconds are copied
    // into the history after a short sealing delay; the UI reads it separately.
    void set_history(NmeaTelemetryHistory* history) noexcept;

private:
    double receipt_ring_[NMEA_RECEIPT_WINDOW] = {};
    int receipt_count_ = 0;
    int receipt_next_ = 0;
    uint64_t talker_activity_tick_ = 0;
    NmeaTelemetryHistory* history_ = nullptr;
    NmeaEpoch pending_epoch_;
    bool seal_armed_ = false;
    int64_t seal_utc_second_ = 0;
    uint64_t seal_tick_ = 0;
    void arm_seal(int64_t utc_unix_ns, uint64_t now_tick) noexcept;
    void push_pending_epoch(uint64_t now_tick) noexcept;
    void check_seal(uint64_t now_tick) noexcept;
    void reset_pending_epoch() noexcept;
    void merge_gsv(const NmeaDecoded& decoded) noexcept;
    void merge_gsa(const NmeaDecoded& decoded) noexcept;
    void merge_vtg(const NmeaDecoded& decoded) noexcept;
    void apply_used_in_fix() noexcept;
    void refresh_sats_in_view() noexcept;
    void reset_fix_merge_state() noexcept;
    void snapshot_fix_into_pending() noexcept;
    bool rmc_offset_current_ = false;
    char last_gsa_talker_[3] = {};
    bool have_last_gsa_ = false;
    unsigned last_gsa_prn_count_ = 0;
    unsigned last_gsa_prns_[NMEA_GSA_MAX_SV] = {};
    // GSV "satellites in view" totals per talker index (GP GL GA GB GI GQ GN;
    // 0 = nothing seen). Multi-constellation totals are summed at seal time.
    unsigned gsv_in_view_by_talker_[7] = {};
    bool have_gsv_combined_ = false;
    unsigned gsv_in_view_combined_ = 0;
};

// Win32 COM port discovery/reader for the Mini's NMEA CDC interface.
using NmeaCallback = void (*)(void* context, const NmeaState& state, unsigned events);

// Optional start parameters. An empty "port" keeps the legacy behaviour of
// auto-detecting the Leo Bodnar Mini CDC port and reconnecting forever. A
// non-empty port opens exactly that COM port once; if it cannot be opened, or
// the device disappears mid-stream, the monitor publishes a disconnected state
// with a clear message and its worker thread exits (is_active() then returns
// false) so the UI can offer another Connect click.
struct NmeaMonitorOptions
{
    wchar_t port[24] = {};
    NmeaTelemetryHistory* history = nullptr;
};

class NmeaMonitor
{
public:
    NmeaMonitor() noexcept = default;
    ~NmeaMonitor();
    NmeaMonitor(const NmeaMonitor&) = delete;
    NmeaMonitor& operator=(const NmeaMonitor&) = delete;

    bool start(NmeaCallback callback, void* context) noexcept;
    bool start(NmeaCallback callback, void* context,
               const NmeaMonitorOptions& options) noexcept;
    void stop() noexcept;
    bool is_running() const noexcept;
    // False once the worker thread has exited on its own (explicit-port mode
    // failure or unplug); true while a start() is still live.
    bool is_active() const noexcept;

private:
    void* impl_ = nullptr;
};
