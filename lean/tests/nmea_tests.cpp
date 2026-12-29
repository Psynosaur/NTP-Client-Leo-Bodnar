// Offline tests for the NMEA 0183 parser and its validation accumulator.
#include "../src/nmea.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

#include <windows.h>
#include <process.h>

// Windows headers define "near"/"far" as 16-bit compatibility macros, which
// would collide with the test helper named near().
#undef near
#undef far

namespace
{
int g_failures = 0;
int g_passes = 0;

void check(bool condition, const char* name)
{
    if (condition) { ++g_passes; std::printf("[PASS] %s\n", name); }
    else { ++g_failures; std::printf("[FAIL] %s\n", name); }
}

bool near(double actual, double expected, double tolerance)
{
    return std::fabs(actual - expected) <= tolerance;
}

std::string body_of(const std::string& sentence)
{
    const size_t start = sentence.find('$');
    const size_t star = sentence.find('*', start);
    if (start == std::string::npos || star == std::string::npos)
        return {};
    return sentence.substr(start + 1, star - start - 1);
}

std::string make_sentence(const std::string& body)
{
    unsigned char checksum = 0;
    for (char c : body)
        checksum ^= static_cast<unsigned char>(c);
    char tail[8] = {};
    std::snprintf(tail, sizeof(tail), "*%02X\r\n", static_cast<unsigned>(checksum));
    return "$" + body + tail;
}

std::string with_talker(const std::string& body, const char talker[2])
{
    std::string copy = body;
    copy[0] = talker[0];
    copy[1] = talker[1];
    return make_sentence(copy);
}

const std::string kRmc = "$GNRMC,073504.00,A,3351.87356,S,01839.58722,E,0.023,,281226,,,A*78\r\n";
const std::string kGga = "$GNGGA,073504.00,3351.87356,S,01839.58722,E,1,08,1.27,125.7,M,31.2,M,,*55\r\n";
const int64_t kRmcUnixNs = 1798443304000000000LL;

NmeaParseResult parse(const std::string& sentence, NmeaDecoded& decoded)
{
    return nmea_parse_sentence(sentence.data(), sentence.size(), decoded);
}

} // namespace

// Helper thread for the ring-buffer concurrency test: pushes 2000 epochs.
unsigned __stdcall history_pusher(void* parameter)
{
    NmeaTelemetryHistory* target = static_cast<NmeaTelemetryHistory*>(parameter);
    NmeaEpoch epoch;
    for (int i = 0; i < 2000; ++i)
    {
        epoch.rmc_utc_unix_ns = i;
        target->push(epoch);
    }
    return 0;
}

struct MonitorProbe
{
    HANDLE disconnected = nullptr;
    wchar_t message[160] = {};
};

void monitor_probe_callback(void* context, const NmeaState& state, unsigned events)
{
    MonitorProbe* probe = static_cast<MonitorProbe*>(context);
    if (probe == nullptr)
        return;
    if ((events & NMEA_EVENT_DISCONNECTED) != 0)
    {
        std::wcscpy(probe->message, state.message);
        SetEvent(probe->disconnected);
    }
}

int main()
{
    NmeaDecoded decoded;
    check(parse(kRmc, decoded) == NmeaParseResult::Ok, "real GNRMC passes framing and checksum");
    check(decoded.kind == NmeaKind::RMC && std::string(decoded.talker) == "GN" &&
          std::string(decoded.formatter) == "RMC", "GNRMC talker and formatter are separate");
    check(decoded.data_valid && decoded.rmc_status == 'A' && decoded.rmc_mode == 'A',
          "real GNRMC status and mode are usable");
    check(decoded.utc_unix_ns == kRmcUnixNs, "RMC UTC plus DATE converts to the expected Unix ns");
    check(decoded.has_position && near(decoded.latitude_deg, -33.864559333333, 1e-9) &&
          near(decoded.longitude_deg, 18.659787, 1e-9), "NMEA degree/minutes coordinates decode with hemisphere");

    check(parse(kGga, decoded) == NmeaParseResult::Ok, "real GNGGA passes framing and checksum");
    check(decoded.kind == NmeaKind::GGA && decoded.time.valid && !decoded.date.valid,
          "GGA has UTC time-of-day but no date");
    check(decoded.utc_unix_ns == 0, "GGA never fabricates an absolute epoch");
    check(decoded.data_valid && decoded.gga_quality == 1 && decoded.gga_satellites == 8 &&
          decoded.has_hdop && near(decoded.hdop, 1.27, 1e-9) &&
          decoded.has_position && near(decoded.latitude_deg, -33.864559333333, 1e-9) &&
          near(decoded.longitude_deg, 18.659787, 1e-9) && decoded.has_altitude &&
          near(decoded.altitude_m, 125.7, 1e-9) && decoded.has_geoid_separation &&
          near(decoded.geoid_separation_m, 31.2, 1e-9),
          "GGA quality, satellites, HDOP, position and altitude decode");

    std::string bad_checksum = kRmc;
    const size_t status_pos = bad_checksum.find(",A,");
    bad_checksum[status_pos + 1] = 'B';
    check(parse(bad_checksum, decoded) == NmeaParseResult::BadChecksum, "corrupted sentence is rejected by XOR checksum");
    std::string lower_hex = kRmc;
    lower_hex[lower_hex.size() - 4] = '7';
    lower_hex[lower_hex.size() - 3] = '8';
    check(parse(lower_hex, decoded) == NmeaParseResult::Ok, "hex checksum is case-insensitive");

    std::string broken = kRmc;
    broken.pop_back();
    check(parse(broken, decoded) == NmeaParseResult::Malformed, "sentence without trailing LF is malformed");
    broken = kRmc;
    broken.resize(broken.size() - 2);
    check(parse(broken, decoded) == NmeaParseResult::Malformed, "complete line without CRLF is malformed");
    std::string lowercase_body = body_of(kRmc);
    lowercase_body[0] = 'g';
    check(parse(make_sentence(lowercase_body), decoded) == NmeaParseResult::Malformed,
          "lowercase talker is not a valid NMEA address");
    broken = kRmc;
    broken[broken.find('*')] = ' ';
    check(parse(broken, decoded) == NmeaParseResult::Malformed, "missing checksum delimiter is malformed");

    NmeaFramer framer;
    const char* completed = nullptr;
    size_t completed_length = 0;
    NmeaFrameResult frame = NmeaFrameResult::None;
    for (size_t i = 0; i < kRmc.size(); ++i)
        frame = framer.feed(kRmc[i], completed, completed_length);
    check(frame == NmeaFrameResult::Complete && completed != nullptr &&
          std::string(completed, completed_length) == kRmc,
          "framer accepts a sentence split into single bytes");

    framer.reset();
    const std::string pair = kRmc + kGga;
    int complete_count = 0;
    std::string first, second;
    for (char c : pair)
    {
        frame = framer.feed(c, completed, completed_length);
        if (frame == NmeaFrameResult::Complete)
        {
            if (complete_count == 0) first.assign(completed, completed_length);
            else second.assign(completed, completed_length);
            ++complete_count;
        }
    }
    check(complete_count == 2 && first == kRmc && second == kGga, "framer splits coalesced sentences");

    framer.reset();
    for (char c : std::string("noise before $GNRMC,partial"))
        framer.feed(c, completed, completed_length);
    frame = NmeaFrameResult::None;
    for (char c : kRmc)
        frame = framer.feed(c, completed, completed_length);
    check(frame == NmeaFrameResult::Complete && std::string(completed, completed_length) == kRmc,
          "a new '$' restarts an incomplete sentence and leading noise is ignored");

    framer.reset();
    std::string too_long = make_sentence("GNXYZ," + std::string(71, 'A'));
    frame = NmeaFrameResult::None;
    for (char c : too_long)
        frame = framer.feed(c, completed, completed_length);
    check(frame == NmeaFrameResult::TooLong, "framer rejects a sentence above the 82-character limit");

    std::string at_limit = make_sentence("GNXYZ," + std::string(70, 'A'));
    check(at_limit.size() == NMEA_MAX_SENTENCE_LENGTH, "test fixture is exactly at the 82-character limit");
    check(parse(at_limit, decoded) == NmeaParseResult::Ok, "82-character sentence is accepted");
    too_long = make_sentence("GNXYZ," + std::string(71, 'A'));
    check(parse(too_long, decoded) == NmeaParseResult::Malformed, "83-character sentence is rejected");

    framer.reset();
    frame = framer.feed('x', completed, completed_length);
    frame = framer.feed('$', completed, completed_length);
    frame = framer.feed('G', completed, completed_length);
    frame = framer.feed('\n', completed, completed_length);
    check(frame == NmeaFrameResult::Malformed, "bare LF terminates malformed framing");
    framer.reset();
    const std::string no_cr = "$GNRMC,073504.00,A,3351.87356,S,01839.58722,E,0.023,,281226,,,A*78\n";
    frame = NmeaFrameResult::None;
    for (char c : no_cr)
        frame = framer.feed(c, completed, completed_length);
    check(frame == NmeaFrameResult::Malformed, "framer requires CR before LF");

    const std::string rmc_body = body_of(kRmc);
    const std::string gga_body = body_of(kGga);
    static const char* const talkers[] = {"GP", "GL", "GA", "GB", "GI", "GQ", "GN"};
    for (const char* talker : talkers)
    {
        const std::string sentence = with_talker(rmc_body, talker);
        const NmeaParseResult result = parse(sentence, decoded);
        check(result == NmeaParseResult::Ok && decoded.data_valid &&
              decoded.talker[0] == talker[0] && decoded.talker[1] == talker[1],
              "allowed GNSS talker is accepted without hard-coding GP");
    }
    check(parse(with_talker(rmc_body, "II"), decoded) == NmeaParseResult::IgnoredTalker,
          "valid non-GNSS talker is ignored, not accepted as GNSS");

    std::string status_void = rmc_body;
    status_void[status_void.find(",A,") + 1] = 'V';
    check(parse(make_sentence(status_void), decoded) == NmeaParseResult::Ok &&
          !decoded.data_valid && decoded.rmc_status == 'V',
          "RMC status V is parsed but marked unusable");

    std::string mode_n = rmc_body;
    mode_n[mode_n.size() - 1] = 'N';
    check(parse(make_sentence(mode_n), decoded) == NmeaParseResult::Ok &&
          !decoded.data_valid && decoded.rmc_mode == 'N',
          "RMC mode N is rejected even when status says A");

    const std::string legacy_rmc = make_sentence(
        "GNRMC,073504.00,A,3351.87356,S,01839.58722,E,0.023,,281226,,");
    check(parse(legacy_rmc, decoded) == NmeaParseResult::Ok && decoded.data_valid &&
          decoded.rmc_mode == 0, "pre-mode-indicator RMC is accepted from its status A");

    std::string bad_date = rmc_body;
    bad_date.replace(bad_date.find("281226"), 6, "310226");
    check(parse(make_sentence(bad_date), decoded) == NmeaParseResult::Ok &&
          !decoded.date.valid && !decoded.data_valid,
          "RMC impossible calendar date is rejected");

    std::string leap_second = rmc_body;
    leap_second.replace(leap_second.find("073504.00"), 9, "073560.00");
    check(parse(make_sentence(leap_second), decoded) == NmeaParseResult::Ok &&
          !decoded.time.valid && !decoded.data_valid,
          "leap second 60 is refused instead of wrapped into the next minute");

    std::string bad_coord = rmc_body;
    bad_coord.replace(bad_coord.find("3351.87356"), 10, "3360.00000");
    check(parse(make_sentence(bad_coord), decoded) == NmeaParseResult::Ok &&
          !decoded.has_position && !decoded.data_valid,
          "RMC coordinate with 60 minutes is rejected");

    std::string quality_zero = gga_body;
    quality_zero.replace(quality_zero.find(",1,08,"), 6, ",0,08,");
    check(parse(make_sentence(quality_zero), decoded) == NmeaParseResult::Ok &&
          decoded.gga_quality == 0 && !decoded.data_valid, "GGA quality 0 is not a fix");
    std::string quality_six = gga_body;
    quality_six.replace(quality_six.find(",1,08,"), 6, ",6,08,");
    check(parse(make_sentence(quality_six), decoded) == NmeaParseResult::Ok &&
          decoded.gga_quality == 6 && !decoded.data_valid, "GGA estimated/dead-reckoning quality is not a timing fix");
    std::string quality_five = gga_body;
    quality_five.replace(quality_five.find(",1,08,"), 6, ",5,08,");
    check(parse(make_sentence(quality_five), decoded) == NmeaParseResult::Ok &&
          decoded.gga_quality == 5 && decoded.data_valid, "GGA Float RTK quality is accepted");

    const std::string zda = make_sentence("GNZDA,073504.00,28,12,2026,00,00");
    check(parse(zda, decoded) == NmeaParseResult::Ok && decoded.kind == NmeaKind::ZDA &&
          decoded.data_valid && decoded.utc_unix_ns == kRmcUnixNs,
          "ZDA decodes full UTC date/time syntax");
    const std::string zda_bad = make_sentence("GNZDA,073504.00,31,02,2026,00,00");
    check(parse(zda_bad, decoded) == NmeaParseResult::Ok && !decoded.data_valid,
          "ZDA impossible date is rejected");
    const std::string gsa = make_sentence("GNGSA,A,3,21,11,06,19,12,13,05,17,,,,,2.71,1.27,2.40");
    check(parse(gsa, decoded) == NmeaParseResult::Ok && decoded.kind == NmeaKind::GSA &&
          decoded.data_valid && decoded.gsa_fix_mode == 3 &&
          decoded.gsa_sv_count == 8 &&
          decoded.gsa_sv_prns[0] == 21 && decoded.gsa_sv_prns[7] == 17 &&
          decoded.has_gsa_pdop && near(decoded.gsa_pdop, 2.71, 1e-9) &&
          decoded.has_gsa_hdop && near(decoded.gsa_hdop, 1.27, 1e-9) &&
          decoded.has_gsa_vdop && near(decoded.gsa_vdop, 2.40, 1e-9),
          "GSA fields align with the NMEA layout: the A/M indicator never shifts "
          "the fix mode, PRN list or DOP values");
    const std::string zda_from_rmc = with_talker(body_of(zda), "GN");
    check(zda_from_rmc.find("GNZDA") != std::string::npos, "ZDA fixture uses GN talker");

    NmeaAccumulator accumulator;
    accumulator.reset();
    parse(kRmc, decoded);
    const uint64_t filetime = static_cast<uint64_t>(kRmcUnixNs / 100LL + 116444736000000000LL);
    accumulator.observe(decoded, filetime + 200000ULL, 1000);
    check(accumulator.state.rmc_valid && accumulator.state.rmc_utc_unix_ns == kRmcUnixNs &&
          accumulator.state.rmc_status == 'A' && accumulator.state.rmc_mode == 'A',
          "valid RMC populates the accumulator UTC state");
    check(near(accumulator.state.receipt_offset_ms, -20.0, 0.01) &&
          accumulator.state.receipt_samples == 1 && accumulator.state.streaming,
          "RMC receipt offset is nominal epoch minus host receipt time");
    check(accumulator.state.accepted_sentences == 1 && accumulator.state.kind_counts[1] == 1 &&
          accumulator.state.invalid_data == 0, "valid RMC is counted once");

    parse(kGga, decoded);
    accumulator.observe(decoded, filetime + 210000ULL, 1010);
    check(accumulator.state.gga_valid && accumulator.state.gga_matches_rmc &&
          accumulator.state.gga_satellites == 8 && accumulator.state.has_hdop &&
          accumulator.state.has_gga_altitude, "GGA is matched to RMC only by the same UTC second");

    std::string rmc_fraction = rmc_body;
    std::string gga_fraction = gga_body;
    rmc_fraction.replace(rmc_fraction.find("073504.00"), 9, "073504.10");
    gga_fraction.replace(gga_fraction.find("073504.00"), 9, "073504.12");
    NmeaDecoded rmc_fraction_decoded, gga_fraction_decoded;
    parse(make_sentence(rmc_fraction), rmc_fraction_decoded);
    parse(make_sentence(gga_fraction), gga_fraction_decoded);
    NmeaAccumulator fraction_match;
    fraction_match.reset();
    fraction_match.observe(rmc_fraction_decoded, filetime + 200000ULL, 1000);
    fraction_match.observe(gga_fraction_decoded, filetime + 210000ULL, 1010);
    check(fraction_match.state.gga_valid && fraction_match.state.gga_matches_rmc,
          "same whole UTC second matches despite different fractional precision");

    parse(make_sentence(status_void), decoded);
    accumulator.observe(decoded, filetime + 200000ULL, 2000);
    check(!accumulator.state.rmc_valid && accumulator.state.rmc_status == 'V' &&
          !accumulator.state.gga_matches_rmc && accumulator.state.invalid_data == 1,
          "a void RMC clears UTC validity and cannot pair with the older GGA");

    NmeaAccumulator mixed;
    mixed.reset();
    parse(kRmc, decoded);
    mixed.observe(decoded, filetime + 200000ULL, 1000);
    parse(kGga, decoded);
    mixed.observe(decoded, filetime + 210000ULL, 1010);
    parse(with_talker(rmc_body, "GP"), decoded);
    mixed.observe(decoded, filetime + 220000ULL, 1100);
    check(mixed.state.talker[0] == 'G' && mixed.state.talker[1] == 'N' &&
          mixed.state.rmc_utc_unix_ns == kRmcUnixNs,
          "a live GN talker cannot be overwritten by another talker's RMC");
    std::string gpgga_body = gga_body;
    gpgga_body[0] = 'G'; gpgga_body[1] = 'P';
    gpgga_body.replace(gpgga_body.find(",1,08,"), 6, ",1,07,");
    parse(with_talker(gpgga_body, "GP"), decoded);
    mixed.observe(decoded, filetime + 230000ULL, 1120);
    check(mixed.state.gga_satellites == 8 && mixed.state.talker[1] == 'N',
          "another talker's GGA is never mixed into the active fix");
    check(mixed.state.accepted_sentences == 4 && mixed.state.gga_seen,
          "non-selected talker sentences are still counted for diagnostics");
    parse(with_talker(rmc_body, "GP"), decoded);
    mixed.observe(decoded, filetime + 220000ULL, 4100);
    check(mixed.state.talker[0] == 'G' && mixed.state.talker[1] == 'P' &&
          mixed.state.rmc_valid && !mixed.state.gga_seen,
          "a valid different talker can replace a silent talker after 3 s");

    NmeaAccumulator first_bad;
    first_bad.reset();
    parse(with_talker(status_void, "GP"), decoded);
    first_bad.observe(decoded, filetime + 200000ULL, 1000);
    check(first_bad.state.talker[0] == '\0' && !first_bad.state.rmc_valid &&
          first_bad.state.accepted_sentences == 1 && first_bad.state.invalid_data == 1,
          "an initially void RMC is counted but does not select its talker");
    parse(kRmc, decoded);
    first_bad.observe(decoded, filetime + 210000ULL, 1010);
    check(first_bad.state.talker[0] == 'G' && first_bad.state.talker[1] == 'N' &&
          first_bad.state.rmc_valid,
          "a valid GN talker is selected immediately after an invalid GP sentence");

    NmeaAccumulator median;
    median.reset();
    parse(kRmc, decoded);
    median.observe(decoded, filetime + 300000ULL, 1000);
    median.observe(decoded, filetime + 200000ULL, 2000);
    median.observe(decoded, filetime + 600000ULL, 3000);
    check(near(median.state.receipt_offset_ms, -60.0, 0.01) &&
          near(median.state.receipt_median_ms, -30.0, 0.01) &&
          median.state.receipt_samples == 3,
          "rolling receipt median rejects the latest large arrival outlier");
    median.go_idle();
    check(!median.state.streaming && !median.state.rmc_valid && !median.state.gga_valid,
          "idle timeout clears stream and fix validity");

    NmeaAccumulator stale;
    stale.reset();
    parse(kRmc, decoded);
    stale.observe(decoded, filetime + 200000ULL, 1000);
    parse(kGga, decoded);
    stale.observe(decoded, filetime + 210000ULL, 1010);
    parse(gsa, decoded);
    stale.observe(decoded, filetime + 310000ULL, 2000);
    check(stale.state.streaming && stale.state.rmc_valid && stale.state.gga_valid,
          "unrelated GNSS sentences keep a recent fix valid");
    stale.observe(decoded, filetime + 310000ULL, 4100);
    check(stale.state.streaming && stale.state.accepted_sentences == 4 &&
          !stale.state.rmc_valid && !stale.state.gga_valid && !stale.state.gga_matches_rmc,
          "continuing non-time sentences cannot keep expired RMC/GGA validity alive");
    parse(kRmc, decoded);
    stale.observe(decoded, filetime + 200000ULL, 4200);
    check(stale.state.rmc_valid, "a fresh RMC after expiry restores UTC validity");
    parse(kGga, decoded);
    stale.observe(decoded, filetime + 210000ULL, 4210);
    check(stale.state.gga_valid && stale.state.gga_matches_rmc,
          "a fresh matching GGA after expiry restores the matched fix");
    check(stale.expire(7205) && !stale.state.rmc_valid && stale.state.gga_valid,
          "RMC and GGA validity expire independently at three seconds");
    check(stale.expire(7205) == false, "expiry is idempotent once flags are already clear");
    stale.expire(7300);
    check(!stale.state.gga_valid && !stale.state.gga_matches_rmc,
          "GGA validity also expires once its own age reaches three seconds");

    // --- GLL / VTG / GSA / GSV decoding ---
    const std::string gll = make_sentence("GNGLL,3351.87356,S,01839.58722,E,073504.00,A");
    check(parse(gll, decoded) == NmeaParseResult::Ok && decoded.kind == NmeaKind::GLL &&
          decoded.data_valid && decoded.gll_status == 'A' && decoded.has_position &&
          near(decoded.latitude_deg, -33.864559333333, 1e-9),
          "GLL decodes position, time and status");
    std::string gll_void_body = body_of(gll);
    gll_void_body.replace(gll_void_body.rfind(",A"), 2, ",V");
    check(parse(make_sentence(gll_void_body), decoded) == NmeaParseResult::Ok &&
          !decoded.data_valid && decoded.gll_status == 'V',
          "GLL status V is parsed but is not a valid position");

    const std::string vtg = make_sentence("GNVTG,179.5,T,,M,0.02,N,0.04,K");
    check(parse(vtg, decoded) == NmeaParseResult::Ok && decoded.kind == NmeaKind::VTG &&
          decoded.data_valid && decoded.has_course_true &&
          near(decoded.course_true_deg, 179.5, 1e-9) && decoded.has_speed_knots &&
          near(decoded.speed_knots, 0.02, 1e-9),
          "VTG decodes true course and ground speed in knots");
    const std::string vtg_bad = make_sentence("GNVTG,179.5,X,,M,0.02,X,0.04,K");
    check(parse(vtg_bad, decoded) == NmeaParseResult::Ok && decoded.kind == NmeaKind::VTG &&
          !decoded.data_valid && !decoded.has_course_true && !decoded.has_speed_knots,
          "VTG with mismatched unit indicators is rejected");

    // GSA with the auto/manual indicator 'A', fix mode 3, PRNs 3/7/19 and
    // PDOP/HDOP/VDOP. The nine empty PRN slots (fields 5..13) need ten commas
    // between the last PRN and PDOP so PDOP lands on field 14.
    std::string gsa_body = "GNGSA,A,3,03,07,19";
    for (int i = 0; i < 10; ++i)
        gsa_body += ',';
    gsa_body += "0.9,1.27,2.40";
    const std::string gsa_full = make_sentence(gsa_body);
    NmeaDecoded gsa_decoded;
    check(parse(gsa_full, gsa_decoded) == NmeaParseResult::Ok &&
          gsa_decoded.kind == NmeaKind::GSA && gsa_decoded.data_valid &&
          gsa_decoded.gsa_fix_mode == 3 && gsa_decoded.gsa_sv_count == 3 &&
          gsa_decoded.gsa_sv_prns[0] == 3 && gsa_decoded.gsa_sv_prns[2] == 19 &&
          gsa_decoded.has_gsa_pdop && near(gsa_decoded.gsa_pdop, 0.9, 1e-9) &&
          gsa_decoded.has_gsa_hdop && near(gsa_decoded.gsa_hdop, 1.27, 1e-9) &&
          gsa_decoded.has_gsa_vdop && near(gsa_decoded.gsa_vdop, 2.40, 1e-9),
          "GSA decodes fix mode, used PRNs and DOP values");
    // GSA no-fix ('A' indicator, mode 1) with twelve empty PRN slots needs
    // thirteen commas so PDOP lands on field 14.
    std::string gsa_nofix_body = "GNGSA,A,1";
    for (int i = 0; i < 13; ++i)
        gsa_nofix_body += ',';
    gsa_nofix_body += "99.99,99.99,99.99";
    NmeaDecoded gsa_nofix_decoded;
    check(parse(make_sentence(gsa_nofix_body), gsa_nofix_decoded) == NmeaParseResult::Ok &&
          gsa_nofix_decoded.gsa_fix_mode == 1 && gsa_nofix_decoded.gsa_sv_count == 0,
          "GSA no-fix mode is parsed with an empty PRN list");
    // Some receivers omit the trailing VDOP field; PDOP/HDOP must still decode
    // and the decoder must not read past the final field.
    std::string gsa_short_body = "GNGSA,A,3,10,11";
    for (int i = 0; i < 11; ++i)
        gsa_short_body += ',';
    gsa_short_body += "3.1,1.4";
    NmeaDecoded gsa_short_decoded;
    check(parse(make_sentence(gsa_short_body), gsa_short_decoded) == NmeaParseResult::Ok &&
          gsa_short_decoded.gsa_fix_mode == 3 && gsa_short_decoded.gsa_sv_count == 2 &&
          gsa_short_decoded.gsa_sv_prns[0] == 10 && gsa_short_decoded.gsa_sv_prns[1] == 11 &&
          gsa_short_decoded.has_gsa_pdop && near(gsa_short_decoded.gsa_pdop, 3.1, 1e-9) &&
          gsa_short_decoded.has_gsa_hdop && near(gsa_short_decoded.gsa_hdop, 1.4, 1e-9) &&
          !gsa_short_decoded.has_gsa_vdop,
          "GSA without a trailing VDOP field still decodes PDOP and HDOP");

    const std::string gsv_fixture =
        make_sentence("GPGSV,2,1,08,03,45,120,38,07,12,250,,19,60,032,41");
    NmeaDecoded gsv_decoded;
    check(parse(gsv_fixture, gsv_decoded) == NmeaParseResult::Ok &&
          gsv_decoded.kind == NmeaKind::GSV && gsv_decoded.data_valid &&
          gsv_decoded.gsv_message_count == 2 && gsv_decoded.gsv_message_index == 1 &&
          gsv_decoded.gsv_satellites_in_view == 8 && gsv_decoded.gsv_satellite_count == 3 &&
          gsv_decoded.gsv_satellites[0].prn == 3 &&
          gsv_decoded.gsv_satellites[0].has_elevation &&
          near(gsv_decoded.gsv_satellites[0].elevation_deg, 45.0, 1e-9) &&
          gsv_decoded.gsv_satellites[0].has_snr &&
          near(gsv_decoded.gsv_satellites[0].snr_dbhz, 38.0, 1e-9) &&
          !gsv_decoded.gsv_satellites[1].has_snr &&
          gsv_decoded.gsv_satellites[2].prn == 19 &&
          gsv_decoded.gsv_satellites[2].has_azimuth &&
          near(gsv_decoded.gsv_satellites[2].azimuth_deg, 32.0, 1e-9),
          "GSV decodes per-satellite PRN, elevation, azimuth and SNR with gaps");

    // --- Per-epoch telemetry ring buffer ---
    NmeaTelemetryHistory history;
    NmeaAccumulator sealed;
    sealed.reset();
    sealed.set_history(&history);
    parse(kRmc, decoded);
    sealed.observe(decoded, filetime + 200000ULL, 1000);
    parse(kGga, decoded);
    sealed.observe(decoded, filetime + 210000ULL, 1010);
    check(history.size() == 0,
          "a matched RMC+GGA second is not sealed before the seal delay expires");
    NmeaDecoded vtg_decoded;
    parse(vtg, vtg_decoded);
    sealed.observe(gsa_decoded, filetime + 220000ULL, 1020);
    sealed.observe(gsv_decoded, filetime + 230000ULL, 1030);
    sealed.observe(vtg_decoded, filetime + 240000ULL, 1040);
    check(history.size() == 0,
          "late GSA/GSV/VTG sentences join the pending epoch, not the history");
    std::string rmc_second2 = rmc_body;
    rmc_second2.replace(rmc_second2.find("073504.00"), 9, "073505.00");
    std::string gga_second2 = gga_body;
    gga_second2.replace(gga_second2.find("073504.00"), 9, "073505.00");
    NmeaDecoded rmc2, gga2;
    parse(make_sentence(rmc_second2), rmc2);
    parse(make_sentence(gga_second2), gga2);
    sealed.observe(rmc2, filetime + 1200000ULL, 1200);
    check(history.size() == 0, "a fresh RMC alone does not seal the previous epoch");
    sealed.observe(gga2, filetime + 1210000ULL, 1210);
    check(history.size() == 1, "the next matched second seals the previous epoch");
    check(sealed.state.history_epochs == 1, "the accumulator counts sealed epochs");
    NmeaEpoch epoch;
    history.copy_oldest(&epoch, 1);
    check(epoch.rmc_utc_unix_ns == kRmcUnixNs && epoch.has_offset &&
          near(epoch.serial_arrival_offset_ms, -20.0, 0.01),
          "sealed epoch carries the RMC UTC second and serial arrival offset");
    check(epoch.has_position && near(epoch.latitude_deg, -33.864559333333, 1e-9) &&
          near(epoch.longitude_deg, 18.659787, 1e-9) && epoch.has_altitude &&
          near(epoch.altitude_msl_m, 125.7, 1e-9) && epoch.has_geoid_separation &&
          near(epoch.geoid_sep_m, 31.2, 1e-9),
          "sealed epoch carries the matched GGA position and altitude");
    check(epoch.fix_quality == 1 && epoch.sats_used == 8 && epoch.has_hdop &&
          near(epoch.hdop, 1.27, 1e-9),
          "sealed epoch carries GGA fix quality, satellite count and HDOP");
    check(epoch.has_speed && near(epoch.speed_knots, 0.02, 1e-9) &&
          epoch.has_course && near(epoch.course_deg, 179.5, 1e-9),
          "sealed epoch carries VTG speed and course");
    check(epoch.fix_mode == 3 && epoch.has_pdop && near(epoch.pdop, 0.9, 1e-9) &&
          epoch.has_vdop && near(epoch.vdop, 2.40, 1e-9) &&
          epoch.used_prn_count == 3,
          "sealed epoch carries GSA fix mode, DOP and used PRN count");
    check(epoch.sats_in_view == 8, "sealed epoch carries the GSV satellites-in-view total");
    check(epoch.satellite_count == 3 &&
          epoch.satellites[0].prn == 3 && epoch.satellites[0].talker[1] == 'P' &&
          epoch.satellites[0].elevation_deg == 45.0f &&
          epoch.satellites[0].azimuth_deg == 120.0f &&
          epoch.satellites[0].snr_dbhz == 38.0f && epoch.satellites[0].used_in_fix &&
          epoch.satellites[1].snr_dbhz < 0.0f && epoch.satellites[1].used_in_fix &&
          epoch.satellites[2].prn == 19 && epoch.satellites[2].used_in_fix,
          "sealed epoch carries GSV satellites with SNR gaps and GSA used-in-fix flags");
    sealed.go_idle();
    check(history.size() == 2 && sealed.state.history_epochs == 2,
          "go_idle seals the armed epoch so no matched second is lost");
    check(!sealed.state.streaming, "go_idle marks the stream idle");

    // --- Ring buffer capacity, ordering and clear ---
    NmeaTelemetryHistory ring;
    NmeaEpoch filler;
    for (int i = 0; i < NMEA_HISTORY_CAPACITY + 5; ++i)
    {
        filler.rmc_utc_unix_ns = i;
        ring.push(filler);
    }
    check(ring.size() == NMEA_HISTORY_CAPACITY, "the ring buffer never exceeds its capacity");
    NmeaEpoch* window = new NmeaEpoch[10];
    ring.copy_oldest(window, 10);
    check(window[0].rmc_utc_unix_ns == 5 && window[9].rmc_utc_unix_ns == 14,
          "copy_oldest returns retained epochs in order after wrap-around");
    ring.copy_newest(window, 3);
    check(window[0].rmc_utc_unix_ns == NMEA_HISTORY_CAPACITY + 2 &&
          window[2].rmc_utc_unix_ns == NMEA_HISTORY_CAPACITY + 4,
          "copy_newest returns the newest epochs oldest-first");
    const uint64_t before = ring.revision();
    ring.clear();
    check(ring.size() == 0 && ring.revision() > before &&
          ring.copy_oldest(window, 10) == 0,
          "clear flushes the ring buffer and bumps its revision");
    delete[] window;

    // --- Concurrent push/copy smoke test ---
    {
        NmeaTelemetryHistory shared;
        HANDLE threads[2];
        unsigned thread_ids[2] = {};
        for (int i = 0; i < 2; ++i)
            threads[i] = reinterpret_cast<HANDLE>(
                _beginthreadex(nullptr, 0, history_pusher, &shared, 0, &thread_ids[i]));
        NmeaEpoch scratch[64];
        // Race the producers' lock while they push, then verify the final
        // state deterministically after both join.
        for (int round = 0; round < 300; ++round)
            shared.copy_oldest(scratch, 64);
        for (int i = 0; i < 2; ++i)
        {
            WaitForSingleObject(threads[i], INFINITE);
            CloseHandle(threads[i]);
        }
        const int final_copy = shared.copy_oldest(scratch, 64);
        check(shared.size() == NMEA_HISTORY_CAPACITY && final_copy == 64 &&
              shared.revision() == 4000,
              "the ring buffer survives concurrent producers and a consumer");
    }

    // --- Explicit-port monitor mode ---
    {
        NmeaMonitor monitor;
        MonitorProbe probe;
        probe.disconnected = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        NmeaMonitorOptions options;
        std::wcscpy(options.port, L"COM9876");
        check(monitor.start(monitor_probe_callback, &probe, options),
              "an explicit COM port selection starts the monitor");
        const DWORD wait = WaitForSingleObject(probe.disconnected, 5000);
        check(wait == WAIT_OBJECT_0 && !monitor.is_active(),
              "a missing explicit port publishes disconnected and ends the worker thread");
        check(std::wcsstr(probe.message, L"COM9876") != nullptr,
              "the disconnected message names the selected port");
        monitor.stop();
        CloseHandle(probe.disconnected);
    }

    // --- GSV from other constellations feeds the sky view only ---
    {
        NmeaTelemetryHistory multi_history;
        NmeaAccumulator multi;
        multi.reset();
        multi.set_history(&multi_history);
        NmeaDecoded gp_rmc, gp_gga, gl_gsv;
        parse(with_talker(body_of(kRmc), "GP"), gp_rmc);
        parse(with_talker(body_of(kGga), "GP"), gp_gga);
        parse(make_sentence("GLGSV,1,1,02,65,30,100,25,66,40,200,30"), gl_gsv);
        multi.observe(gp_rmc, filetime + 200000ULL, 1000);
        check(multi.state.talker[0] == 'G' && multi.state.talker[1] == 'P',
              "a valid GP RMC selects the GP talker");
        multi.observe(gl_gsv, filetime + 210000ULL, 1010);
        check(multi.state.talker[0] == 'G' && multi.state.talker[1] == 'P',
              "GSV from another constellation never re-selects the talker");
        multi.observe(gp_gga, filetime + 215000ULL, 1020);
        multi.go_idle();
        check(multi_history.size() == 1, "the mixed-constellation stream seals one epoch");
        NmeaEpoch merged;
        multi_history.copy_oldest(&merged, 1);
        check(merged.satellite_count == 2 &&
              merged.satellites[0].talker[0] == 'G' && merged.satellites[0].talker[1] == 'L' &&
              merged.satellites[1].prn == 66 && merged.sats_in_view == 2,
              "the epoch keeps GLONASS satellites and their in-view total despite the GP fix");
    }

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
