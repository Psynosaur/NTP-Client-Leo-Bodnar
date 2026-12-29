#pragma once

// NMEA 0183 statistics path for the Leo Bodnar Mini's USB CDC interface
// (firmware v1.20 and later). This is a monitor/comparison feed only: it never
// changes the clock. The sentence parser and framing buffer are pure and are
// covered by the offline test program.

#include <cstddef>
#include <cstdint>
#include <cwchar>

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
};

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

private:
    double receipt_ring_[NMEA_RECEIPT_WINDOW] = {};
    int receipt_count_ = 0;
    int receipt_next_ = 0;
    uint64_t talker_activity_tick_ = 0;
};

// Win32 COM port discovery/reader for the Mini's NMEA CDC interface.
using NmeaCallback = void (*)(void* context, const NmeaState& state, unsigned events);

class NmeaMonitor
{
public:
    NmeaMonitor() noexcept = default;
    ~NmeaMonitor();
    NmeaMonitor(const NmeaMonitor&) = delete;
    NmeaMonitor& operator=(const NmeaMonitor&) = delete;

    bool start(NmeaCallback callback, void* context) noexcept;
    void stop() noexcept;
    bool is_running() const noexcept;

private:
    void* impl_ = nullptr;
};
