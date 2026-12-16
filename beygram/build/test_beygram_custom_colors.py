"""Contracts for ported Android custom colours (appearance overrides)."""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "Telegram/SourceFiles"
APPEARANCE_H = SOURCE / "ui/beygram/beygram_appearance.h"
APPEARANCE_CPP = SOURCE / "ui/beygram/beygram_appearance.cpp"
EMBEDDED_H = SOURCE / "window/themes/window_themes_embedded.h"
EMBEDDED_CPP = SOURCE / "window/themes/window_themes_embedded.cpp"
THEME_CPP = SOURCE / "window/themes/window_theme.cpp"
SETTINGS_CPP = SOURCE / "settings/sections/settings_chat.cpp"
LANG_STRINGS = ROOT / "Telegram/Resources/langs/lang.strings"
PALETTE_KEYS = ROOT / "beygram/theme/palette_keys.txt"
CMAKELISTS = ROOT / "Telegram/CMakeLists.txt"
TEST_CORE_CMAKE = ROOT / "Telegram/cmake/test_core_settings.cmake"


def read(path):
    return path.read_text(encoding="utf-8")


class CustomColoursContractTest(unittest.TestCase):
    def test_palette_overrides_use_only_real_keys(self):
        cpp = read(APPEARANCE_CPP)
        keys = re.findall(r'put\("([^"]+)"', cpp)
        known = {
            line.strip()
            for line in read(PALETTE_KEYS).splitlines()
            if line.strip() and not line.startswith("//")
        }
        self.assertTrue(keys)
        self.assertEqual(len(keys), len(set(keys)), "duplicate palette keys")
        self.assertEqual([key for key in keys if key not in known], [])
        for required in (
            "msgOutBg",
            "msgOutBgSelected",
            "historyTextInFg",
            "historyTextOutFg",
            "msgInDateFg",
            "msgOutDateFg",
            "windowBgActive",
            "activeButtonFg",
            "dialogsBgActive",
            "windowActiveTextFg",
            "historyLinkInFg",
        ):
            self.assertIn(required, keys)

    def test_android_swatches_and_models(self):
        header = read(APPEARANCE_H)
        cpp = read(APPEARANCE_CPP)
        for name in (
            "AccentChoices",
            "BubbleChoices",
            "TextChoices",
            "TimeChoices",
            "GetContrastIssues",
            "ToJson",
            "FromJson",
            "OverridePaletteColors",
        ):
            self.assertIn(name, header)
        self.assertEqual(cpp.count("QColor(0x"), 8 + 9 + 2 + 2 + 3 + 3)
        self.assertIn("kMinTextContrast", cpp)
        self.assertIn("kMinAccentContrast", cpp)
        self.assertRegex(cpp, r"accent_color")
        self.assertRegex(cpp, r"outgoing_bubble_color")
        self.assertRegex(cpp, r"message_text_color")
        self.assertRegex(cpp, r"message_time_color")

    def test_persistence_and_palette_hooks(self):
        header = read(EMBEDDED_H)
        cpp = read(EMBEDDED_CPP)
        theme = read(THEME_CPP)
        self.assertIn("BeyGramAppearanceOverrides", header)
        self.assertIn("SaveBeyGramAppearanceOverrides", header)
        self.assertIn("ApplyBeyGramOverrides", header)
        self.assertIn("BeyGramResolvedTokens", header)
        self.assertIn('u"tdata/beygram-appearance.json"_q', cpp)
        self.assertIn("QJsonDocument::fromJson", cpp)
        self.assertIn("QJsonDocument(Ui::BeyGram::ToJson(overrides))", cpp)
        self.assertIn("ApplyBeyGramOverrides(instance.palette, EmbeddedType::Default)", theme)
        self.assertIn("ApplyBeyGramOverridesToCurrent(*type)", theme)
        self.assertGreaterEqual(theme.count("ApplyBeyGramOverrides(out->palette, *type)"), 2)
        self.assertIn("ApplyBeyGramOverrides(*result, type)", cpp)

    def test_settings_ui_and_language_keys(self):
        settings = read(SETTINGS_CPP)
        self.assertIn("ShowBeyGramCustomColorsBox", settings)
        self.assertIn("BeyGramColorChoiceRow", settings)
        self.assertIn("tr::lng_settings_beygram_custom_colors()", settings)
        self.assertIn("SaveBeyGramAppearanceOverrides(*draft)", settings)
        self.assertIn("ApplySavedBeyGramAppearance()", settings)
        self.assertIn("issues.blocking()", settings)
        strings = read(LANG_STRINGS)
        for key in (
            "lng_settings_beygram_custom_colors",
            "lng_settings_beygram_custom_colors_summary",
            "lng_settings_beygram_accent",
            "lng_settings_beygram_outgoing",
            "lng_settings_beygram_message_text",
            "lng_settings_beygram_message_time",
            "lng_settings_beygram_default",
            "lng_settings_beygram_reset_colors",
            "lng_settings_beygram_warning_bubble",
            "lng_settings_beygram_warning_message",
            "lng_settings_beygram_warning_accent",
            "lng_settings_beygram_custom_colors_note",
        ):
            self.assertIn(f'"{key}" = ', strings)

    def test_build_targets_include_appearance_module(self):
        for path in (CMAKELISTS, TEST_CORE_CMAKE):
            text = read(path)
            self.assertIn("ui/beygram/beygram_appearance.cpp", text)
            self.assertIn("ui/beygram/beygram_appearance.h", text)
        self.assertTrue(
            (ROOT / "tools/beygram/test_beygram_appearance.cpp").is_file()
        )
        self.assertTrue(
            (ROOT / "tools/beygram/run_beygram_appearance_test.py").is_file()
        )


if __name__ == "__main__":
    unittest.main()
