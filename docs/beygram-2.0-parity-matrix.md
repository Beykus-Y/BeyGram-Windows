# BeyGram Windows 2.0 — 7-State Audit & Android Parity Matrix

Reference baseline:
- **Android**: `Beykus-Y/BeyGram` (`DEV` branch)
- **Windows**: `Beykus-Y/BeyGram-Windows` (`feature/beygram-2.0-parity` vs `main`)

## Honest 7-State Audit (vs `main`)

Legend: **Yes** = verified in source; **Partial** = core/chrome present, deeper UX screens pending; **No** = not yet done; **Pending** = blocked by active gaming constraint (full C++/CMake compile prohibited).

| Subsystem | 1. Архитектурная заготовка | 2. Реализованная логика | 3. Подключение к приложению | 4. Доступность через UI | 5. Статическая проверка | 6. Требуется компиляция | 7. Требуется runtime-тестирование |
| --- | --- | --- | --- | --- | --- | --- | --- |
| **Safe Config Loader (`.env` / `beygram.env`)** | Yes | Yes (`core/beygram_config.*`) | Yes (`YandexMusicClient`, `Diagnostics`) | Implicit (status in Diagnostics) | Yes (secret hygiene test) | Yes | Yes |
| **Design System v2 (5 Styles, Density, Shape, Motion)** | Yes | Yes (`beygram_design_system.*`) | Yes (`main_window.cpp`, `chat_style_radius.cpp`, `dialogs_layout.cpp`) | Yes (`settings_beygram_appearance.*` + Live Preview) | Yes | Yes | Yes |
| **Theme-Aware Glass & Win11 DWM Mica/Acrylic** | Yes | Yes (`beygram_glass.*`) | Yes (`main_window.cpp`, `top_bar_widget.cpp`, `compose_controls.cpp`, `media_view_overlay_widget.cpp`) | Yes (auto on `LiquidGlass` / `Signature`) | Yes | Yes | Yes (Win10/Win11) |
| **GLSL GPU Ambient Shader + Power-Saving Throttle** | Yes | Yes (`beygram_ambient_shader.*`, `beygram_gl_backdrop.*`) | Yes (`BeyGramMusicPlayerWidget`, `PowerSaving::kChatEffects`) | Yes (Music Space + software fallback) | Yes | Yes | Yes (GPU + fallback) |
| **Per-Chat Appearance Overrides** | Yes | Yes (`beygram_chat_appearance.*`) | Partial (store & live preview wired; per-chat menu entry pending) | Partial (`BeyGramChatPreviewWidget` in Settings) | Yes | Yes | Yes |
| **Global Music Service (`BeyGramMusicService`)** | Yes | Yes (`beygram_music_service.*`) | Yes (`core/application.cpp` `run()` / `~Application()`) | Yes (`window_main_menu.cpp`, `tray.cpp`) | Yes | Yes | Yes |
| **FFmpeg Ring-Buffer Audio + 10-Band EQ + Dual-Deck BG Mix** | Yes | Yes (`beygram_audio_engine.*`) | Yes (`BeyGramMusicService`) | Yes (`BeyGramMusicPlayerWidget`) | Yes | Yes | Yes (audio + crossfade) |
| **Yandex Music (Device Flow, DPAPI, Wave, Likes, Search, Lyrics)** | Yes | Yes (`yandex_music_client.*`) | Yes (`BeyGramMusicService`) | Yes (`BeyGramMusicPlayerWidget` Yandex tab) | Yes | Yes | Yes (OAuth + API) |
| **BG Kinetic / Word-Timed Karaoke / LRCLIB** | Yes | Yes (`beygram_lyrics_engine.*`) | Yes (`BeyGramMusicService`) | Yes (`BeyGramMusicPlayerWidget`) | Yes | Yes | Yes |
| **Persistent Docked Mini-Player** | Yes | Yes (`beygram_mini_player.*`) | Yes (`dialogs_widget.cpp` `putBottomButton`) | Yes (bottom of chat list) | Yes | Yes | Yes |
| **Windows WinRT SMTC + Tray Music Controls** | Yes | Yes (`beygram_smtc_bridge.*`) | Yes (`BeyGramMusicService`, `tray.cpp`) | Yes (Win11 media flyout + Tray) | Yes | Yes | Yes |
| **Profile Music Playback** | Yes | Yes (`BeyGramMusicModel::profileMusic`) | Yes (`info_profile_inner_widget.cpp` `showSavedMusic`) | Yes (Profile + Player button) | Yes | Yes | Yes |
| **BeyGram Network (Mihomo Child Process + Job Object)** | Yes | Yes (`mihomo_profile.*`, `mihomo_manager.*`) | Yes (`core/application.cpp` `setCurrentProxy` + `checkProxyRotation`) | Yes (`settings_beygram_network.*`) | Yes | Yes | Yes (no-VPN Telegram) |
| **Stealth 2.0 (Typing, Read Receipts, Schedule, Exceptions)** | Yes | Yes (`beygram_stealth.*`) | Yes (`api_send_progress.cpp`, `data_histories.cpp` `!force`) | Yes (`settings_beygram_hub.*`) | Yes | Yes | Yes |
| **Trigger Words** | Yes | Yes (`beygram_triggers.*`) | Yes (`window/notifications_manager.cpp`) | Yes (`settings_beygram_hub.*`) | Yes | Yes | Yes |
| **BG Camera 2 (DirectShow + HW H.264 + Configurable Ducking)** | Yes | Yes (`bg_camera_manager.*`, `bg_camera_dialog.*`) | Yes (`history_view_compose_controls.cpp`, `BeyGramMusicService`) | Yes (Chat attach menu + Settings hub) | Yes | Yes | Yes (webcam + FFmpeg) |
| **BG Speech (Reuse Native Telegram Dictation)** | Yes | Yes (upstream `speech/` + `Settings::DictationBox`) | Yes (`settings_beygram_hub.cpp` -> `DictationBox`) | Yes (`settings_beygram_hub.*` & Chat dictation) | Yes | Yes | Yes |
| **Sanitized Diagnostic Report** | Yes | Yes (`beygram_diagnostics.*`) | Yes (all subsystems) | Yes (`settings_beygram_hub.*` Copy button) | Yes | Yes | Yes |
| **Full Profile Cover / Stories / Context Menu Deep Redesign** | Partial | Partial (theme/palette tokens) | Partial (`OverridePaletteColors`) | Partial | Yes | Yes | Yes |
