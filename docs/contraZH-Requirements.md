# Requirements

What the GenOnline build (`RTS_BUILD_GENERALS_ONLINE=ON`) needs beside the game. This covers
`generalszh.exe` and the cheats build `generalszh_c.exe`, both 32-bit, and their 64-bit builds
`generalszh_x64.exe` and `generalszh_c_x64.exe`.

## Shipped with the exe

A release includes these files next to the exe. The build copies `discord-rpc.dll` and
`CrashReportHandler.exe` there, and `GenOnline/tools/pack_genonline_data.py` writes the data pack,
see [Generals Online](contraZH-Generals-Online.md).

| File | Needed | Without it |
|---|---|---|
| `genonline_zerohour@2026.12.5.gpk` | Yes | GenOnline menus and art missing |
| `discord-rpc.dll`, for a 64-bit exe `discord-rpc_x64.dll` | Optional | No Discord rich presence |
| `CrashReportHandler.exe` | Only with `GENONLINE_SENTRY_DSN` set | No crash reports. Contra's builds leave the DSN empty, so they never use it |

`steam_api.dll` (`steam_api64.dll` for a 64-bit exe) is not shipped. The exe loads it only when the
game folder already has one, and runs without Steam otherwise.

## Built into the exe

Notes:
* `GameNetworkingSockets.dll` - GameNetworkingSockets with WebRTC, the peer to peer transport
* `libprotobuf.dll`, `abseil_dll.dll` - Protocol Buffers and Abseil
* `libcrypto-3.dll`, `libssl-3.dll` - OpenSSL 3
* `libcurl.dll` - libcurl, with nghttp2, nghttp3 and ngtcp2
* `zlib1.dll` - zlib
* `sentry.dll` - Sentry
* Opus 1.5.2, the voice chat codec, is linked into every exe, offline builds included. CMake fetches its source at configure time.
* Older Generals Online builds shipped these as DLLs. This build links them into the exe as static libraries from the vcpkg triplet `x86-windows-static-md`, so a release needs none of them. Monocypher is linked in the same way.
