"""Contracts for the BeyGram Desktop appearance wiring (no compiler needed).

Guards the five built-in theme slots, generated palette resources, theme
picker labels, default-theme palette hook, accent serialization bound and
build-target source lists.
"""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "Telegram/SourceFiles"
EMBEDDED_H = SOURCE / "window/themes/window_themes_embedded.h"
EMBEDDED_CPP = SOURCE / "window/themes/window_themes_embedded.cpp"
THEME_CPP = SOURCE / "window/themes/window_theme.cpp"
SETTINGS_CPP = SOURCE / "settings/sections/settings_chat.cpp"
LANG_STRINGS = ROOT / "Telegram/Resources/langs/lang.strings"
QRC = ROOT / "Telegram/Resources/qrc/telegram/telegram.qrc"
CMAKELISTS = ROOT / "Telegram/CMakeLists.txt"
TEST_CORE_CMAKE = ROOT / "Telegram/cmake/test_core_settings.cmake"
TEST_CORE_CC = SOURCE / "tests/test_core_settings.cc"


def read(path):
    return path.read_text(encoding="utf-8")


class AppearanceWiringTest(unittest.TestCase):
    def test_embedded_types_and_default_resource(self):
        header = read(EMBEDDED_H)
        self.assertRegex(header, r"enum class EmbeddedType \{[^}]*BeyGramAmoled")
        self.assertIn("EmbeddedPaletteResource(EmbeddedType type)", header)
        cpp = read(EMBEDDED_CPP)
        self.assertIn('#include "ui/beygram/beygram_theme.h"', cpp)
        self.assertRegex(cpp, r"constexpr auto kMaxAccentColors = 8;")
        for preset, mode in (
            ("Default", "Preset::Warm, Mode::Light"),
            ("DayBlue", "Preset::Graphite, Mode::Light"),
            ("Night", "Preset::Warm, Mode::Dark"),
            ("NightGreen", "Preset::Graphite, Mode::Dark"),
            ("BeyGramAmoled", "Preset::Warm, Mode::Amoled"),
        ):
            self.assertRegex(
                cpp,
                rf"case EmbeddedType::{preset}:\s*return Ui::BeyGram::TokensFor\({mode}, false\);",
            )
        self.assertIn('QStringLiteral(":/gui/beygram-warm-light.tdesktop-theme")', cpp)
        self.assertIn(
            '":/gui/beygram-warm-amoled.tdesktop-theme"',
            cpp,
        )
        self.assertIn("case EmbeddedType::BeyGramAmoled:", cpp)
        self.assertIn("kWarmDarkFile", cpp)
        self.assertIn("kWarmLightFile", cpp)

    def test_theme_picker_labels_and_night_grouping(self):
        strings = read(LANG_STRINGS)
        for key in (
            "lng_settings_theme_beygram_warm",
            "lng_settings_theme_beygram_graphite",
            "lng_settings_theme_beygram_warm_dark",
            "lng_settings_theme_beygram_graphite_dark",
            "lng_settings_theme_beygram_amoled",
        ):
            self.assertIn(f'"{key}" = ', strings)
        cpp = read(EMBEDDED_CPP)
        for key in (
            "tr::lng_settings_theme_beygram_warm",
            "tr::lng_settings_theme_beygram_graphite",
            "tr::lng_settings_theme_beygram_warm_dark",
            "tr::lng_settings_theme_beygram_graphite_dark",
            "tr::lng_settings_theme_beygram_amoled",
        ):
            self.assertIn(key, cpp)
        settings = read(SETTINGS_CPP)
        switch = settings[settings.index("const auto isNight"):]
        switch = switch[:switch.index("};")]
        self.assertRegex(
            switch,
            r"case Type::Default:\s*case Type::DayBlue:\s*return false;",
        )
        self.assertRegex(
            switch,
            r"case Type::Night:\s*case Type::NightGreen:\s*case Type::BeyGramAmoled:\s*return true;",
        )

    def test_default_palette_overlay(self):
        cpp = read(THEME_CPP)
        body = cpp[cpp.index("void ChatBackground::applyDefaultThemeAccentColorizer()"):]
        body = body[:body.index("\n}\n")]
        self.assertIn(
            "EmbeddedPaletteResource(EmbeddedType::Default)",
            body,
        )
        self.assertIn("LoadTheme(", body)
        self.assertIn("style::main_palette::apply(instance.palette);", body)
        self.assertIn("style::main_palette::reset(colorizer);", body)

    def test_generated_palette_resources_are_plain_text(self):
        resources = ROOT / "Telegram/Resources"
        for name in (
            "beygram-warm-light.tdesktop-theme",
            "beygram-warm-amoled.tdesktop-theme",
            "day-blue.tdesktop-theme",
            "night.tdesktop-theme",
            "night-green.tdesktop-theme",
        ):
            path = resources / name
            self.assertTrue(path.is_file(), name)
            data = path.read_bytes()
            self.assertFalse(data.startswith(b"PK"), f"{name} must not be a zip")
            text = data.decode("utf-8")
            self.assertRegex(text, r"windowBg:\s*#[0-9a-fA-F]{6};")
        qrc = read(QRC)
        self.assertIn(
            '<file alias="beygram-warm-light.tdesktop-theme">'
            "../../beygram-warm-light.tdesktop-theme</file>",
            qrc,
        )
        self.assertIn(
            '<file alias="beygram-warm-amoled.tdesktop-theme">'
            "../../beygram-warm-amoled.tdesktop-theme</file>",
            qrc,
        )

    def test_build_targets_include_token_module(self):
        cmake = read(CMAKELISTS)
        self.assertIn("ui/beygram/beygram_theme.cpp", cmake)
        self.assertIn("ui/beygram/beygram_theme.h", cmake)
        core_cmake = read(TEST_CORE_CMAKE)
        self.assertIn("ui/beygram/beygram_theme.cpp", core_cmake)
        self.assertIn("ui/beygram/beygram_theme.h", core_cmake)

    def test_accent_serialization_bound_allows_five_themes(self):
        cpp = read(EMBEDDED_CPP)
        self.assertIn(
            "case EmbeddedType::NightGreen:\n\t\tcase EmbeddedType::BeyGramAmoled:",
            cpp,
        )
        test = read(TEST_CORE_CC)
        self.assertIn("CheckNineAccentsRejected", test)
        self.assertIn('"0000004c" "00000009"', test)


if __name__ == "__main__":
    unittest.main()
