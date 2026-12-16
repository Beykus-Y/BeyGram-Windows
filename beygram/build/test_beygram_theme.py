"""Source and parity contracts for the BeyGram desktop token engine.

These checks run without Qt or submodules. They guard the public API, Android
preset colour parity, the isolated Qt-only dependency boundary and the local
compiler test runner.
"""
from pathlib import Path
import re
import unittest


ROOT = Path(__file__).resolve().parents[2]
MODULE_DIR = ROOT / "Telegram/SourceFiles/ui/beygram"
HEADER = MODULE_DIR / "beygram_theme.h"
SOURCE = MODULE_DIR / "beygram_theme.cpp"
TEST_CPP = ROOT / "tools/beygram/test_beygram_theme.cpp"
RUNNER = ROOT / "tools/beygram/run_beygram_theme_test.py"


def read(path):
    return path.read_text(encoding="utf-8")


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    return re.sub(r"//[^\n]*", " ", text)


def normalized(text):
    return re.sub(r"\s+", " ", strip_comments(text)).strip()


PRESET_FIELDS = {
    "WarmLightTokens": {
        "bg": "FAF8F5",
        "surface": "FFFFFF",
        "surface2": "F3EFEA",
        "line": "ECE7E0",
        "text": "1E1B18",
        "muted": "67625B",
        "accent": "6A4FDC",
        "accentSoft": "EEE9FE",
        "accentInk": "4B33B5",
        "onAccent": "FFFFFF",
        "bubbleOut": "E6DEFD",
        "ok": "DDF5EC",
        "okInk": "0F6B57",
        "warn": "FFF1D6",
        "warnInk": "7A4B00",
        "danger": "B42318",
    },
    "WarmDarkTokens": {
        "bg": "161417",
        "surface": "1F1C21",
        "surface2": "2A262C",
        "line": "2E2A30",
        "text": "F3EFEA",
        "muted": "A39C95",
        "accent": "A894FF",
        "accentSoft": "2D2750",
        "accentInk": "CFC4FF",
        "onAccent": "16131F",
        "bubbleOut": "2E2952",
        "ok": "15332B",
        "okInk": "8BE0CF",
        "warn": "3A2D16",
        "warnInk": "FFD28A",
        "danger": "F97066",
    },
    "GraphiteLightTokens": {
        "bg": "F5F6F8",
        "surface": "FFFFFF",
        "surface2": "ECEEF2",
        "line": "DFE2E8",
        "text": "1B1D22",
        "muted": "596170",
        "accent": "3B5BDB",
        "accentSoft": "E3E9FB",
        "accentInk": "2B45A8",
        "onAccent": "FFFFFF",
        "bubbleOut": "DCE4F8",
        "ok": "DDF3EA",
        "okInk": "0F6B57",
        "warn": "FFF1D6",
        "warnInk": "7A4B00",
        "danger": "B42318",
    },
    "GraphiteDarkTokens": {
        "bg": "16181C",
        "surface": "1F2227",
        "surface2": "2A2E35",
        "line": "2C3038",
        "text": "EEF0F3",
        "muted": "9AA1AC",
        "accent": "8FA6FF",
        "accentSoft": "26305A",
        "accentInk": "C5D1FF",
        "onAccent": "111527",
        "bubbleOut": "2A3360",
        "ok": "15332B",
        "okInk": "8BE0CF",
        "warn": "3A2D16",
        "warnInk": "FFD28A",
        "danger": "F97066",
    },
}

AMOLED_OVERRIDES = {
    "bg": "000000",
    "surface": "121214",
    "surface2": "1C1C20",
    "line": "26262B",
}


class BeyGramThemeTokensTest(unittest.TestCase):
    def assert_regex(self, text, pattern, description):
        self.assertRegex(
            text,
            pattern,
            f"missing {description} in beygram_theme.h",
        )

    def test_module_files_exist_with_repo_license_header(self):
        for path in (HEADER, SOURCE, TEST_CPP, RUNNER):
            self.assertTrue(path.is_file(), f"missing {path.relative_to(ROOT)}")
        for path in (HEADER, SOURCE):
            text = read(path)
            self.assertTrue(text.startswith("/*"), f"{path.name} lacks block comment header")
            header = text.split("*/", 1)[0]
            self.assertIn("This file is part of Telegram Desktop", header)
            self.assertIn("LEGAL", header)

    def test_public_api_declarations_are_present(self):
        header = normalized(read(HEADER))
        self.assertIn("namespace Ui::BeyGram", header)

        preset = re.search(r"enum\s+class\s+ThemePreset\s*\{(.*?)\}", header)
        self.assertIsNotNone(preset, "ThemePreset enum missing")
        self.assertEqual(
            [item.strip() for item in preset.group(1).split(",") if item.strip()],
            ["Warm", "Graphite"],
        )
        mode = re.search(r"enum\s+class\s+ThemeMode\s*\{(.*?)\}", header)
        self.assertIsNotNone(mode, "ThemeMode enum missing")
        self.assertEqual(
            [item.strip() for item in mode.group(1).split(",") if item.strip()],
            ["FollowSystem", "Light", "Dark", "Amoled"],
        )

        tokens = re.search(r"struct\s+ColorTokens\s*\{(.*?)\}", header)
        self.assertIsNotNone(tokens, "ColorTokens struct missing")
        fields = re.findall(r"QColor\s+(\w+)\s*;", tokens.group(1))
        self.assertEqual(
            set(fields),
            {
                "bg", "surface", "surface2", "line", "text", "muted",
                "accent", "accentSoft", "accentInk", "onAccent", "bubbleOut",
                "ok", "okInk", "warn", "warnInk", "danger",
                "bubbleText", "bubbleTime",
            },
        )

        self.assert_regex(header, r"kMinTextContrast = 4\.5\b", "kMinTextContrast")
        self.assert_regex(header, r"kMinAccentContrast = 3(?:\.0+)?\b", "kMinAccentContrast")
        self.assert_regex(
            header,
            r"double\s+ContrastRatio\s*\(\s*const\s+QColor\s*&\s*a\s*,\s*const\s+QColor\s*&\s*b\s*\)",
            "ContrastRatio declaration",
        )
        self.assert_regex(
            header,
            r"bool\s+IsDarkMode\s*\(\s*ThemeMode\s+mode\s*,\s*bool\s+systemDark\s*\)",
            "IsDarkMode declaration",
        )
        self.assert_regex(
            header,
            r"ColorTokens\s+TokensFor\s*\(\s*ThemePreset\s+preset\s*,\s*ThemeMode\s+mode\s*,\s*bool\s+systemDark\s*\)",
            "TokensFor preset declaration",
        )
        optional = r"std::optional\s*<\s*QColor\s*>\s*"
        self.assert_regex(
            header,
            rf"ColorTokens\s+TokensFor\s*\(\s*ThemePreset\s+preset\s*,\s*ThemeMode\s+mode\s*,\s*bool\s+systemDark\s*,\s*"
            rf"{optional}accentColor\s*,\s*{optional}outgoingBubbleColor\s*=\s*std::nullopt\s*,\s*"
            rf"{optional}messageTextColor\s*=\s*std::nullopt\s*,\s*"
            rf"{optional}messageTimeColor\s*=\s*std::nullopt\s*\)",
            "TokensFor overrides declaration",
        )
        self.assert_regex(
            header,
            rf"ColorTokens\s+WithOverrides\s*\(\s*const\s+ColorTokens\s*&\s*tokens\s*,\s*"
            rf"{optional}accentColor\s*,\s*{optional}outgoingBubbleColor\s*,\s*bool\s+dark\s*,\s*"
            rf"{optional}messageTextColor\s*=\s*std::nullopt\s*,\s*"
            rf"{optional}messageTimeColor\s*=\s*std::nullopt\s*\)",
            "WithOverrides declaration",
        )
        self.assert_regex(
            header,
            r"QColor\s+ReadableOnColor\s*\(\s*const\s+QColor\s*&\s*fill\s*\)",
            "ReadableOnColor declaration",
        )
        self.assert_regex(
            header,
            r"QColor\s+LerpColor\s*\(\s*const\s+QColor\s*&\s*from\s*,\s*const\s+QColor\s*&\s*to\s*,\s*double\s+amount\s*\)",
            "LerpColor declaration",
        )

    def test_preset_hex_values_match_android_presets(self):
        source = read(SOURCE)
        source_lower = source.lower()
        expected_hex = set()
        for fields in PRESET_FIELDS.values():
            expected_hex.update(value.lower() for value in fields.values())
        expected_hex.update(value.lower() for value in AMOLED_OVERRIDES.values())
        missing = sorted(
            value for value in expected_hex if f"0x{value}" not in source_lower
        )
        self.assertFalse(
            missing,
            f"missing preset hex literals in beygram_theme.cpp: {missing}",
        )

        blocks = re.findall(
            r"ColorTokens\s+\w+\s*\(\s*\)\s*\{([^{}]*)\}",
            source,
            flags=re.S,
        )
        parsed = []
        for body in blocks:
            assignments = {
                field: value.upper()
                for field, value in re.findall(
                    r"tokens\s*\.\s*(\w+)\s*=\s*(?:[A-Za-z_]\w*\s*\(\s*)?0x([0-9A-Fa-f]{6})",
                    body,
                )
            }
            if not assignments:
                continue
            self.assertRegex(
                body,
                r"tokens\s*\.\s*bubbleText\s*=\s*tokens\s*\.\s*text",
                "preset defaults bubbleText to text",
            )
            self.assertRegex(
                body,
                r"tokens\s*\.\s*bubbleTime\s*=\s*tokens\s*\.\s*muted",
                "preset defaults bubbleTime to muted",
            )
            parsed.append(assignments)

        expected_blocks = sorted(
            (sorted(fields.items()) for fields in PRESET_FIELDS.values()),
        )
        self.assertEqual(
            sorted(sorted(block.items()) for block in parsed),
            expected_blocks,
            "preset token values drifted from BeyGram Android Color.kt",
        )

        normalized_source = normalized(source)
        self.assertIn("ThemeMode::Amoled", normalized_source)
        for field, value in AMOLED_OVERRIDES.items():
            self.assertRegex(
                normalized_source,
                rf"tokens\.{field} = FromHex\(0x{value}\);",
                f"AMOLED override for {field}",
            )

    def test_module_only_depends_on_qt_core_gui_and_std(self):
        own_header = "ui/beygram/beygram_theme.h"
        std_header = re.compile(r"^<[a-z_][a-z0-9_]*>$")
        qt_header = re.compile(r"^<Qt(?:Core|Gui)/[^>]+>$")
        for path in (HEADER, SOURCE):
            text = read(path)
            includes = re.findall(
                r"^\s*#\s*include\s*([<\"][^>\"]+[>\"])",
                text,
                flags=re.M,
            )
            self.assertTrue(includes, f"{path.name} has no includes")
            for include in includes:
                with self.subTest(file=path.name, include=include):
                    if path is SOURCE and include == f'"{own_header}"':
                        continue
                    self.assertTrue(
                        qt_header.match(include) or std_header.match(include),
                        f"non Qt/std include in {path.name}: {include}",
                    )
            lowered = text.lower()
            self.assertNotIn("lib_ui", lowered)
            includes_text = " ".join(includes)
            self.assertNotIn("Telegram", includes_text)
            self.assertNotIn("QtWidgets", includes_text)

    def test_runner_builds_module_and_test_with_strict_flags(self):
        self.assertTrue(RUNNER.is_file())
        runner = read(RUNNER)
        self.assertIn("test_beygram_theme.cpp", runner)
        self.assertIn("ui/beygram/beygram_theme.cpp", runner)
        self.assertIn("Qt6Gui", runner)
        self.assertIn("pkg-config", runner)
        self.assertIn("TemporaryDirectory", runner)
        self.assertIn("CXX", runner)
        for flag in ("-std=c++20", "-fPIC", "-Wall", "-Wextra", "-Werror"):
            self.assertIn(flag, runner)
        self.assertIn('"ui/beygram/beygram_theme.h"', read(TEST_CPP))


if __name__ == "__main__":
    unittest.main()
