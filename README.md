# NTP Client

This repository now contains only the lean native Win32 NTP client rewrite under
[`lean/`](lean/README.md) - a small C++/Win32 program that talks NTPv4 directly over
UDP/123 with no NI/CVI runtime, .NET, Java, installer, or extra DLLs.

The legacy implementation that used to live at the root of this repository - the
LabWindows/CVI GUI and the Visual Studio DLL/LIB/console projects - has been removed.
We are not going to maintain that path any further.

**Thanks to the original author:** the lean client's protocol behaviour, NTP UI metrics
and icon are based on the work of **Jakub Parez**, author of
[NTP-Client](https://github.com/parezj/NTP-Client) (CTU/VIN), distributed under the
WTFPL. Thank you for the original client that made this rewrite possible; the removed
legacy code remains available in his repository.

