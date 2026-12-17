# BeyGram Windows 2.0 — Android Parity Matrix

Reference baseline:
- **Android**: `Beykus-Y/BeyGram` (`DEV` branch)
- **Windows**: `Beykus-Y/BeyGram-Windows` (`feature/beygram-2.0-parity` from `main`, base Telegram Desktop `7.5.3` / BeyGram `0.0.1.0`)

Status legend:
- **Implemented**: Feature-complete and wired on Windows.
- **Partial**: Core logic or first slice present; needs deeper integration or remaining sub-features.
- **Missing**: Not yet implemented on Windows.
- **Needs Redesign**: Present as stock Telegram Desktop UI; requires BeyGram 2.0 visual/UX overhaul.
- **Platform Adaptation**: Adapted intentionally for Windows desktop ergonomics (mouse, keyboard, DPI, multi-window, SMTC, DPAPI, Job Objects).

## 1. Visual Identity & Design System v2

| Feature | Android Reference | Windows Status | Notes / Target Module |
| --- | --- | --- | --- |
| Warm / Graphite / AMOLED Palettes | `Color.kt`, `ThemePresets.kt` | **Implemented** | `ui/beygram/beygram_theme.{h,cpp}`, `beygram/theme/generate_theme.py` |
| Custom Colours & WCAG Contrast Guard | `AppearanceCustomColorsScreen.kt`, `ThemeOverrides.kt` | **Implemented** | `ui/beygram/beygram_appearance.{h,cpp}`, `tdata/beygram-appearance.json` |
| Design System v2 (5 Styles: Default, M2, M3, LiquidGlass, Signature) | `docs/design-system-v2.md` | **Implemented (Wired)** | `ui/beygram/beygram_design_system.{h,cpp}`, `window/main_window.cpp` |
| Glass Quality / Density / Bubble Shape / Motion Presets | `AppearanceConfig.kt` | **Implemented (Wired)** | `settings_beygram_appearance.{h,cpp}` linked from `settings_main.cpp` |
| Liquid Glass, DWM Mica/Acrylic & GLSL Ambient Shader | `docs/liquid-glass.md` | **Implemented (Active GLSL)** | `ui/beygram/beygram_glass.{h,cpp}`, `beygram_ambient_shader.{h,cpp}`, `beygram_gl_backdrop.{h,cpp}` |
| Main Screen, Chat List, Bubbles, TopBar, Composer, Intro | `ChatsScreen`, `ChatScreen` | **Implemented (Core Chrome)** | `dialogs_layout.cpp`, `chat_style_radius.cpp`, `history_view_top_bar_widget.cpp`, `history_view_compose_controls.cpp`, `intro_widget.cpp` |
| Per-Chat Appearance & Live Chat Preview | `AppearanceChatScreen` | **Implemented** | `ui/beygram/beygram_chat_appearance.{h,cpp}`, `settings_beygram_appearance.cpp` |
| Profiles, Media Viewer, Stories, Context Menus | `ProfileScreen`, `MediaViewer` | **Partial (Platform Adapted)** | Upstream `Info::Saved::MakeMusic` + Design System v2 palette tokens; deeper custom media-viewer/stories chrome pending |

## 2. BeyGram Network (Built-in Proxy Core)

| Feature | Android Reference | Windows Status | Notes / Target Module |
| --- | --- | --- | --- |
| Built-in Mihomo Core Management | `docs/vpn-mihomo.md`, `data/vpn` | **Implemented (Core)** | `beygram/network/mihomo_manager.{h,cpp}` (isolated child process + Win32 Job Object) |
| YAML / URI / Base64 Subscription Normalization | `vpn-mihomo.md` | **Implemented** | `beygram/network/mihomo_profile.{h,cpp}` |
| Loopback SOCKS5 + Random Auth + Dynamic Port | `mihomo-loopback` | **Implemented** | `QTcpServer` free-port probe + random `user:pass` |
| Server List, Delay Test (`web.telegram.org`), Auto-Select | `getProxies`, `testDelay` | **Implemented** | `MihomoManager::TestAllDelays()` + auto-switch on sustained connecting |
| Safe Core Update & Sanitized Diagnostics | `vpn-mihomo.md` | **Implemented** | SHA-256 verification + secret/URL redaction |
| Network Settings UI | `ProxyScreen` | **Implemented** | `settings/sections/settings_beygram_network.{h,cpp}` |

## 3. BeyGram Music 2.0 & Yandex Music

| Feature | Android Reference | Windows Status | Notes / Target Module |
| --- | --- | --- | --- |
| Yandex Music OAuth Device Flow & API Client | `data/yandex`, `docs/yandex-music-integration.md` | **Implemented** | `beygram/music/yandex_music_client.{h,cpp}` (DPAPI token storage on Windows) |
| Yandex Search, Likes, Playlists, My Wave, Direct Audio, Lyrics | `MarshalX` OpenAPI | **Implemented** | `YandexMusicClient` with `MP3_SALT` MD5 & `SIGN_KEY` HMAC-SHA256 |
| Unified Player Model (Queue, History, Shuffle/Repeat, Restore, Smart Preview) | `playback/` | **Implemented** | `beygram/music/beygram_music_model.{h,cpp}` |
| 10-Band Equalizer & BG Mix (Crossfade / Silence Trim) | `media/bgmix` | **Implemented (Model/UI)** | `BeyGramMusicModel` (DSP audio-graph hookup requires native audio pipeline integration) |
| BG Kinetic & Synchronized Lyrics / Karaoke (LRC + Word-Timed + LRCLIB) | `docs/bg-kinetic.md`, `data/lyrics` | **Implemented** | `beygram/music/beygram_lyrics_engine.{h,cpp}` + `BeyGramMusicPlayerWidget` |
| BG Wave Visualizer & Expandable Mini/Full Player | `media/bgwave` | **Implemented** | `beygram/music/beygram_music_player_widget.{h,cpp}` |
| Windows SMTC & Media Keys Bridge | Android MediaSession | **Platform Adaptation** | `beygram/music/beygram_smtc_bridge.{h,cpp}` |
| Profile Music Metadata | `docs/profile-music.md` | **Partial** | Model support present; Telegram profile bio/status pinning UI pending |

## 4. General Functional Parity

| Feature | Android Reference | Windows Status | Notes / Target Module |
| --- | --- | --- | --- |
| Stealth 2.0 (Read Receipts, Typing, Ghost Online, Exceptions, Schedule) | `docs/stealth-2-audit.md` | **Implemented (Policy)** | `beygram/features/beygram_stealth.{h,cpp}` (MTP send-hook wiring pending compile test) |
| Trigger Words (Substring & Regex Highlight Rules) | `docs/trigger-words.md` | **Implemented (Engine)** | `beygram/features/beygram_triggers.{h,cpp}` |
| Sanitized Diagnostic Reports | `diagnostics/` | **Implemented** | `beygram/features/beygram_diagnostics.{h,cpp}` |
| Unified BeyGram Settings Hub | `BeyGramSettingsScreen` | **Implemented** | `settings/sections/settings_beygram_hub.{h,cpp}` |
| BG Speech (Desktop Dictation & Transcription) | `docs/bg-speech-feasibility.md` | **Implemented (Local Worker)** | `beygram/speech/bg_speech_engine.{h,cpp}` (async TinyASR/Whisper worker) |
| BG Camera 2 (Webcam DirectShow + HW H.264 Video Notes) | `docs/bg-camera-2-baseline.md` | **Implemented (Desktop Capture)** | `beygram/camera/bg_camera_manager.{h,cpp}` (DirectShow + NVENC/AMF/QSV/x264 + #1376 coexistence) |
| Signed GitHub OTA Client | `beygram/ota/README.md` | **Partial** | Existing signed OTA client; disabled in manual builds until DEV trust pin |
| Premium Emoji, Stickers/GIFs, Reactions, Stories, Quote, Media Editor | Upstream Telegram | **Implemented (Upstream)** | Inherited from Telegram Desktop 7.5.3; visual polish under Design System v2 ongoing |
