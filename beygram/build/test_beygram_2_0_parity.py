import pathlib
import re
import unittest

REPO_ROOT = pathlib.Path(__file__).resolve().parents[2]
SOURCE_ROOT = REPO_ROOT / "Telegram" / "SourceFiles"
CMAKE_PATH = REPO_ROOT / "Telegram" / "CMakeLists.txt"
LANG_PATH = REPO_ROOT / "Telegram" / "Resources" / "langs" / "lang.strings"

NEW_SOURCE_FILES = [
    "core/beygram_config.h",
    "core/beygram_config.cpp",
    "ui/beygram/beygram_ambient_shader.h",
    "ui/beygram/beygram_ambient_shader.cpp",
    "ui/beygram/beygram_chat_appearance.h",
    "ui/beygram/beygram_chat_appearance.cpp",
    "ui/beygram/beygram_design_system.h",
    "ui/beygram/beygram_design_system.cpp",
    "ui/beygram/beygram_gl_backdrop.h",
    "ui/beygram/beygram_gl_backdrop.cpp",
    "ui/beygram/beygram_glass.h",
    "ui/beygram/beygram_glass.cpp",
    "beygram/music/beygram_audio_engine.h",
    "beygram/music/beygram_audio_engine.cpp",
    "beygram/music/beygram_mini_player.h",
    "beygram/music/beygram_mini_player.cpp",
    "beygram/music/yandex_music_types.h",
    "beygram/music/yandex_music_client.h",
    "beygram/music/yandex_music_client.cpp",
    "beygram/music/beygram_lyrics_engine.h",
    "beygram/music/beygram_lyrics_engine.cpp",
    "beygram/music/beygram_music_model.h",
    "beygram/music/beygram_music_model.cpp",
    "beygram/music/beygram_smtc_bridge.h",
    "beygram/music/beygram_smtc_bridge.cpp",
    "beygram/music/beygram_music_player_widget.h",
    "beygram/music/beygram_music_player_widget.cpp",
    "beygram/music/beygram_music_service.h",
    "beygram/music/beygram_music_service.cpp",
    "beygram/network/mihomo_profile.h",
    "beygram/network/mihomo_profile.cpp",
    "beygram/network/mihomo_manager.h",
    "beygram/network/mihomo_manager.cpp",
    "beygram/features/beygram_stealth.h",
    "beygram/features/beygram_stealth.cpp",
    "beygram/features/beygram_triggers.h",
    "beygram/features/beygram_triggers.cpp",
    "beygram/features/beygram_diagnostics.h",
    "beygram/features/beygram_diagnostics.cpp",
    "beygram/camera/bg_camera_dialog.h",
    "beygram/camera/bg_camera_dialog.cpp",
    "beygram/camera/bg_camera_manager.h",
    "beygram/camera/bg_camera_manager.cpp",
    "settings/sections/settings_beygram_appearance.h",
    "settings/sections/settings_beygram_appearance.cpp",
    "settings/sections/settings_beygram_network.h",
    "settings/sections/settings_beygram_network.cpp",
    "settings/sections/settings_beygram_hub.h",
    "settings/sections/settings_beygram_hub.cpp",
]


class BeyGram20ParityTest(unittest.TestCase):
    def test_files_exist_utf8_no_bom_and_cmake_registered(self) -> None:
        cmake_text = CMAKE_PATH.read_text(encoding="utf-8")
        for rel in NEW_SOURCE_FILES:
            path = SOURCE_ROOT / rel
            self.assertTrue(path.exists(), f"Missing {rel}")
            raw = path.read_bytes()
            self.assertFalse(raw.startswith(b"\xef\xbb\xbf"), f"UTF-8 BOM in {rel}")
            raw.decode("utf-8")
            self.assertIn(rel, cmake_text, f"{rel} not registered in Telegram/CMakeLists.txt")

    def test_all_beygram_lang_keys_defined(self) -> None:
        lang_text = LANG_PATH.read_text(encoding="utf-8")
        defined = set(re.findall(r'^"(lng_beygram_[^"]+)"\s*=', lang_text, re.MULTILINE))
        used: set[str] = set()
        for rel in NEW_SOURCE_FILES:
            content = (SOURCE_ROOT / rel).read_text(encoding="utf-8")
            used.update(re.findall(r"tr::(lng_beygram_[a-zA-Z0-9_]+)", content))
        missing = sorted(used - defined)
        self.assertEqual(missing, [], f"Missing lang.strings keys: {missing}")

    def test_secret_hygiene_and_env_example(self) -> None:
        gitignore = (REPO_ROOT / ".gitignore").read_text(encoding="utf-8")
        self.assertIn(".env", gitignore)
        self.assertIn("beygram.env", gitignore)

        env_example = (REPO_ROOT / ".env.example").read_text(encoding="utf-8")
        for line in env_example.splitlines():
            stripped = line.strip()
            if not stripped or stripped.startswith("#"):
                continue
            self.assertTrue(stripped.endswith("="), f"Non-empty value in .env.example: {stripped}")

    def test_end_to_end_app_wiring(self) -> None:
        wiring_checks = [
            ("settings/sections/settings_main.cpp", "BeyGramHubId()"),
            ("window/window_main_menu.cpp", "BeyGramMusicService::Instance()"),
            ("window/main_window.cpp", "ApplyWindowBackdrop("),
            ("dialogs/ui/dialogs_layout.cpp", "CurrentDesignProfile()"),
            ("history/view/history_view_top_bar_widget.cpp", "PaintGlassSurface("),
            ("history/view/controls/history_view_compose_controls.cpp", "PaintGlassSurface("),
            ("core/application.cpp", "MihomoManager::Instance()"),
            ("api/api_send_progress.cpp", "shouldSuppressAction("),
            ("data/data_histories.cpp", "shouldSuppressReadReceipt("),
            ("window/notifications_manager.cpp", "TriggerWordsEngine::Instance()"),
            ("ui/chat/chat_style_radius.cpp", "BeyGram::CurrentDesignProfile()"),
            ("intro/intro_widget.cpp", "PaintAmbientBackdrop("),
            ("beygram/music/beygram_music_player_widget.cpp", "BeyGramGlBackdrop"),
            ("tray.cpp", "BeyGramMusicService::Instance()"),
            ("dialogs/dialogs_widget.cpp", "_beygramMiniPlayer"),
            ("media/view/media_view_overlay_widget.cpp", "PaintGlassSurface("),
            ("core/application.cpp", "BeyGramMusicService::Instance()"),
            ("beygram/camera/bg_camera_manager.cpp", "setDuckingFactor"),
            ("info/profile/info_profile_inner_widget.cpp", "playProfileMusic("),
            ("settings/sections/settings_beygram_hub.cpp", "Settings::DictationBox"),
            ("history/view/controls/history_view_compose_controls.cpp", "BgCameraDialog"),
            ("beygram/music/beygram_music_model.h", "duckOnVoiceOrVideoCapture"),
        ]
        for rel, marker in wiring_checks:
            text = (SOURCE_ROOT / rel).read_text(encoding="utf-8")
            self.assertIn(marker, text, f"Expected wiring marker '{marker}' missing in {rel}")

    def test_no_known_invalid_symbols(self) -> None:
        forbidden = (
            "Ui::AddButtonWithIcon",
            "st::menuIconProxy",
            "st::settingsCheck,",
            "st::settingsCheckPadding",
            "st::settingsSubsectionTitle",
        )
        for rel in NEW_SOURCE_FILES:
            text = (SOURCE_ROOT / rel).read_text(encoding="utf-8")
            for sym in forbidden:
                self.assertNotIn(sym, text, f"Invalid symbol '{sym}' found in {rel}")

    def test_docs_present(self) -> None:
        for doc in (
            "docs/beygram-2.0-parity-matrix.md",
            "docs/beygram-2.0-network-adr.md",
            "docs/beygram-2.0-unverified-changes.md",
        ):
            self.assertTrue((REPO_ROOT / doc).exists(), f"Missing {doc}")


if __name__ == "__main__":
    unittest.main()
