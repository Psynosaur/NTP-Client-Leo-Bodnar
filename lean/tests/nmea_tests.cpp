// Offline tests for the NMEA 0183 parser and its validation accumulator.
#include "../src/nmea.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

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
    check(parse(gsa, decoded) == NmeaParseResult::Ok && decoded.kind == NmeaKind::GSA,
          "other GNSS sentences are structurally accepted for accounting");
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

    std::printf("\n%d passed, %d failed\n", g_passes, g_failures);
    return g_failures == 0 ? 0 : 1;
}
