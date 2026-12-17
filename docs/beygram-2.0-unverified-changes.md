# BeyGram Windows 2.0 — Post-Gaming Verification Checklist

All code changes on branch `feature/beygram-2.0-parity` were authored while full C++/CMake compilation and runtime execution were **disabled** due to active gaming constraints.

Once the system is idle, run the following verification steps before merging `feature/beygram-2.0-parity` into `DEV` / `main`:

## 1. Build Verification (Windows x64)
> **CMake Probe Result (2026-12-17, inside 10-CPU / 10-GB Job Object):**
> `cmake -S . -B out_probe -DTDESKTOP_API_TEST=ON` detected MSVC `19.44.35216.0` and Windows SDK `10.0.26100.0`, and exited with `CMAKE_PROBE_EXIT=1` at `cmake/external/qt/package.cmake` because prebuilt Telegram Desktop dependencies (`Libraries\win64\Qt-6.12.1`, FFmpeg, OpenSSL, etc.) are not present on this host.
> Standalone MSVC C++20 behavioral tests (`tools/beygram/test_beygram_2_0_dsp_and_logic.cpp`) compiled with `/std:c++20 /EHsc /W4 /WX` and passed (`MSVC_TEST_EXIT=0`).

1. Prepare dependencies (once, outside gaming session) or run on the Windows CI runner:
   ```powershell
   .\beygram\build\run-capped-build.ps1 -CommandLine 'cmake --build out --config Debug --target Telegram -- /m:4 /p:CL_MPCount=2'
   ```
   Or using the BeyGram build script:
   ```powershell
   .\beygram\build\build-windows.ps1 -Configuration Release -PortableOnly
   ```
   Then package optional runtime components (`mihomo.exe`):
   ```powershell
   .\beygram\build\package-runtime-components.ps1 -TargetPortableDir .\dist\BeyGram-win64-portable
   ```
2. Verify all new translation units compile cleanly with MSVC 14.44 / C++20 and link into `BeyGram.exe`:
   - `core/beygram_config.{h,cpp}`
   - `ui/beygram/beygram_design_system.{h,cpp}`
   - `ui/beygram/beygram_glass.{h,cpp}`
   - `ui/beygram/beygram_appearance.{h,cpp}`
   - `beygram/music/yandex_music_types.h`
   - `beygram/music/yandex_music_client.{h,cpp}`
   - `beygram/music/beygram_lyrics_engine.{h,cpp}`
   - `beygram/music/beygram_music_model.{h,cpp}`
   - `beygram/music/beygram_music_player_widget.{h,cpp}`
   - `beygram/music/beygram_smtc_bridge.{h,cpp}`
   - `beygram/network/mihomo_profile.{h,cpp}`
   - `beygram/network/mihomo_manager.{h,cpp}`
   - `beygram/features/beygram_stealth.{h,cpp}`
   - `beygram/features/beygram_triggers.{h,cpp}`
   - `beygram/features/beygram_diagnostics.{h,cpp}`
   - `settings/sections/settings_beygram_appearance.{h,cpp}`
   - `settings/sections/settings_beygram_network.{h,cpp}`
   - `settings/sections/settings_beygram_hub.{h,cpp}`
3. Verify `Telegram/Resources/langs/lang.strings` parses with zero duplicate/malformed keys during codegen.

## 2. Runtime & Functional Acceptance
- **Design System v2 & Glass**: Switch between `Default`, `Material2`, `Material3`, `LiquidGlass`, `Signature` and `Auto/High/Balanced/Lite` glass quality; verify DPI scaling (100%, 150%, 200%) and Windows 11 DWM Mica/Acrylic fallback.
- **BeyGram Music & Yandex Music**:
  - Test `BeyGram::Config` loading from environment / `beygram.env` without leaking secrets in logs.
  - Test Yandex OAuth Device Flow, Search, Likes, Playlists, My Wave, and synced lyrics.
  - Test BG Kinetic word-timed rendering, Karaoke mode, 10-band EQ UI, Queue/History persistence, and Windows SMTC metadata/media keys.
- **BeyGram Network (Mihomo)**:
  - Import YAML, URI list, and Base64 subscription; verify normalized YAML keeps `allow-lan: false` and `tun.enable: false`.
  - Start `mihomo.exe` on dynamic loopback port; verify `TestAllDelays()` against `https://web.telegram.org/`, auto-switch on disconnect, and clean process termination via Win32 Job Object on app exit/crash.
- **Stealth 2.0, Triggers & Diagnostics**:
  - Toggle Stealth 2.0 schedule & peer exceptions; verify `tdata/beygram-features.json` persistence.
  - Export diagnostic report and confirm zero tokens, secrets, or subscription URLs appear.
