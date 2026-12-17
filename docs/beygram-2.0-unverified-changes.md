# BeyGram Windows 2.0 — Build Status & Post-Gaming Runtime QA Checklist

Full Windows x64 Release compilation, linking, portable packaging, and non-GUI automated tests on `feature/beygram-2.0-parity` are **PASSED** using the permanent build environment at `D:\Agents\Beygram_Desktop_Compile`.

## 1. Verified Build & Automated Checks (2026-12-18)
- **Permanent Environment**: `D:\Agents\Beygram_Desktop_Compile` (`Qt 6.12.1` static Debug+Release, `tg_owt`, `tde2e`, `tdesktop_rust` Rust `1.96.1`, `ffmpeg`, `openssl3`, `tg_angle`, etc.).
- **Compiled & Linked Binaries** (under Job Object cap: 10 CPUs, 14 GiB RAM, `BelowNormal`, `/MP2`, no-PDB Release link):
  - `BeyGram.exe` (`325.92 MB`, PE/AMD64 verified)
  - `modules\x64\TelegramWidgetHelper.exe` (`13.09 MB`, PE/AMD64 verified)
  - Portable package: `D:\Agents\Beygram_Desktop_Compile\Artifacts\BeyGram-0.0.1.0-win64-portable.zip` (`106.03 MB`) including `modules\x64\d3d\d3dcompiler_47.dll`, `zlib1.dll`, `THIRD_PARTY_NOTICES_BEYGRAM.txt`, `beygram-build.json`, `LICENSE`, `LEGAL`.
- **Automated Non-GUI Tests**:
  - `python beygram/theme/generate_theme.py --check` -> `THEME_EXIT=0` (5 theme files up to date)
  - `python -m unittest discover -s beygram/build -p "test_*.py"` -> `61/61 PASSED` (`UNITTEST_EXIT=0`)
  - `cl /std:c++20 /EHsc /W4 /WX tools/beygram/test_beygram_2_0_dsp_and_logic.cpp` -> `ALL_BEYGRAM_2_0_CPP_BEHAVIORAL_TESTS_PASSED` (`exit 0`)

Once the gaming session ends, run the following **manual GUI / runtime QA checklist** without launching over the game:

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
