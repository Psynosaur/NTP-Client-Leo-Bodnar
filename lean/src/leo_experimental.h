#pragma once

// Leo Bodnar Mini GPSDO support is experimental and is compiled only into the
// NtpClient-LeoExperimental.exe / ntpclient-cli-LeoExperimental.exe builds.
// The standard NtpClient.exe / ntpclient-cli.exe are built without
// -DNTP_LEO_EXPERIMENTAL=1: they contain only the multi-reference NTP client
// and link no GPSDO, NMEA or clock-rate steering code.
#ifndef NTP_LEO_EXPERIMENTAL
#define NTP_LEO_EXPERIMENTAL 0
#endif

#if NTP_LEO_EXPERIMENTAL
#define NTP_LEO_ENABLED 1
#else
#define NTP_LEO_ENABLED 0
#endif
