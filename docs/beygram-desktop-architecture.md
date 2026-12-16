# BeyGram Desktop architecture: single binary and external components

This note records why BeyGram Desktop ships as one executable, what that means
for memory and build times, and how optional Android-ported features should be
integrated on desktop.

## Why the core is one executable

BeyGram Desktop keeps Telegram Desktop's upstream build layout: `lib_base`,
`lib_ui`, `lib_storage`, `lib_webrtc`, `lib_ffmpeg`, `lib_tgcalls`, `td_ui` and
the application sources are static libraries linked into one target
(`Telegram`, packaged as `BeyGram.exe` on Windows and `BeyGram` on Linux). In
the Linux `centos_env` container Qt, OpenSSL, FFmpeg/WebRTC and most other
dependencies are also linked statically. The project deliberately does not
rewrite this architecture (`BEYGRAM.md`, upstream build docs, and the desktop
handoff).

The Linux Release executable used for local verification is about 534 MB
(`533,674,568` bytes). It is **not stripped** and includes static libraries and
symbols; that number is a file/build artifact size, not resident memory and not
a Windows package size.

## Single binary does not mean the whole file is copied into RAM

The OS loader maps an executable as an image (ELF segments on Linux, PE image
sections on Windows) and faults pages in on demand:

- read-only code and rodata pages are file-backed, shareable between processes
  and evictable under memory pressure;
- only pages actually executed, plus writable data, heap, decoded media/caches,
  GPU/render buffers and thread stacks, count toward the process working set;
- the virtual size reported by some tools includes untouched mappings and is
  much larger than the private memory cost.

On the local Linux Xvfb smoke run with software `llvmpipe` rendering the freshly
started app had roughly 400 MB RSS; that figure includes software GL and
startup caches and is not a Windows or end-user memory measurement. Release
builds can be stripped and split into separate debug symbols to shrink the
file and update payload without changing runtime behavior.

## Trade-offs

**Benefits of the monolithic upstream layout**

- simple deployment: one executable, no DLL version skew or missing runtime
  libraries for users;
- stable internal ABI between UI, storage, networking and MTProto code;
- link-time optimization and inlining across the whole client;
- matches Telegram Desktop's tested Windows/Linux/macOS build recipes and
  upstream updates.

**Costs**

- long compile/link times: on the 12-vCPU / 14 GB Linux test machine a clean
  2652-step build took roughly 2 hours, small incremental rebuilds with the
  final link take ~2–5 minutes, and a branch/language-resource rebuild of ~270
  translation units takes ~20–35 minutes; the link alone takes ~1–2 minutes;
- changing any source requires relinking the whole client, which made the
  Windows hosted lane sensitive to RAM/commit limits and job timeouts;
- optional heavy subsystems cannot be installed, updated or killed
  independently, and a native crash in any subsystem takes down the client;
- static initializers/data tables of all linked subsystems run or occupy
  memory even when a feature is unused (code pages are still paged lazily).

## Desktop adaptation policy

Do not split the core UI/MTProto/storage application into DLLs just for the
sake of it: that would be a large cross-platform rewrite with ABI and upstream
merge costs. For Android-ported functionality:

1. Keep the core client in the main executable.
2. Put **external heavy engines in isolated child processes** where they have
   their own lifecycle, licensing or failure domain. The planned **Mihomo**
   port is the model: a pinned desktop `mihomo` binary runs as a loopback SOCKS
   proxy with random credentials and a disabled external controller; the Qt
   client talks to it through normal SOCKS settings and can stop/restart it
   independently. This mirrors Android's local loopback SOCKS model without
   embedding a native core into the client image or using a system VPN/TUN.
3. Optional media/lyrics/music workers and converters can follow the same
   process boundary, or be loaded as dynamic libraries only if profiling shows
   a real footprint/startup benefit.
4. Release engineering should strip binaries, keep debug symbols out of
   packages, measure real working-set/RSS on Windows and Linux, and keep
   optional features lazily loaded rather than adding eager static data.
5. User data stays outside the binary: generated `.tdesktop-theme` resources,
   `tdata/beygram-appearance.json`, profiles, caches and downloaded tools live
   in the profile/working directory.

## Build credentials and identifiers (reference)

- Desktop builds take Telegram API credentials at CMake time
  (`-D TDESKTOP_API_ID=... -D TDESKTOP_API_HASH=...`), supplied by repository
  secrets `BEYGRAM_API_ID`/`BEYGRAM_API_HASH` in CI. Local UI smoke builds use
  the explicit test-only `TDESKTOP_API_TEST=ON` credentials (rate-limited;
  `API_ID_PUBLISHED_FLOOD` on login is expected) and are never ship builds.
- `YANDEX_MUSIC_CLIENT_ID`/`YANDEX_MUSIC_CLIENT_SECRET` and Android
  `yandexMusicClientId`/`yandexMusicClientSecret`/`yandexMusicLyricsSignKey`
  are integration inputs for Yandex services, not part of the current
  appearance slice.
- Platform identifiers stay native: Windows uses `BeyGram.exe`,
  `BeyGram.BeyGramDesktop`, its own single-instance GUID and
  `%APPDATA%\BeyGram Desktop`; Linux uses the `BeyGram` binary and
  `org.beygram.desktop` app id. Desktop product version (`0.0.1.0` in
  `core/beygram.h` / `Telegram/build/version`) is independent from Android's
  `0.0.8.0`.
