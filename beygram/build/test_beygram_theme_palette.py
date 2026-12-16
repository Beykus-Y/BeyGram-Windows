"""Tests for BeyGram Desktop's generated .tdesktop-theme palettes.

Pure standard-library unittest suite. It runs without git submodules,
network access, Qt, or a compiler:

    PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover \
        -s beygram/build -p 'test_beygram_theme_palette.py'
"""

from __future__ import annotations

import os
import re
import subprocess
import sys
import types
import unittest
import zipfile
from pathlib import Path
from xml.etree import ElementTree

REPO_ROOT = Path(__file__).resolve().parents[2]
THEME_DIR = REPO_ROOT / "beygram" / "theme"
KEYS_FILE = THEME_DIR / "palette_keys.txt"
GENERATOR = THEME_DIR / "generate_theme.py"
RESOURCES = REPO_ROOT / "Telegram" / "Resources"
QRC_FILE = RESOURCES / "qrc" / "telegram" / "telegram.qrc"

PALETTE_PIN = "947266b0ffbc8624c20eac787cf7095fe4927530"

THEME_FILES = {
    "warm_light": "beygram-warm-light.tdesktop-theme",
    "warm_dark": "night.tdesktop-theme",
    "graphite_light": "day-blue.tdesktop-theme",
    "graphite_dark": "night-green.tdesktop-theme",
    "warm_amoled": "beygram-warm-amoled.tdesktop-theme",
}

DARK_THEMES = {"warm_dark", "graphite_dark", "warm_amoled"}

# Accepted Android token values (Color.kt), hardcoded independently of the
# generator so a silent token change fails this test.
EXPECTED_TOKENS = {
    "warm_light": {
        "bg": "#faf8f5",
        "surface": "#ffffff",
        "surface2": "#f3efea",
        "line": "#ece7e0",
        "text": "#1e1b18",
        "muted": "#67625b",
        "accent": "#6a4fdc",
        "accentSoft": "#eee9fe",
        "accentInk": "#4b33b5",
        "onAccent": "#ffffff",
        "bubbleOut": "#e6defd",
        "ok": "#ddf5ec",
        "okInk": "#0f6b57",
        "warn": "#fff1d6",
        "warnInk": "#7a4b00",
        "danger": "#b42318",
        "bubbleText": "#1e1b18",
        "bubbleTime": "#67625b",
    },
    "warm_dark": {
        "bg": "#161417",
        "surface": "#1f1c21",
        "surface2": "#2a262c",
        "line": "#2e2a30",
        "text": "#f3efea",
        "muted": "#a39c95",
        "accent": "#a894ff",
        "accentSoft": "#2d2750",
        "accentInk": "#cfc4ff",
        "onAccent": "#16131f",
        "bubbleOut": "#2e2952",
        "ok": "#15332b",
        "okInk": "#8be0cf",
        "warn": "#3a2d16",
        "warnInk": "#ffd28a",
        "danger": "#f97066",
        "bubbleText": "#f3efea",
        "bubbleTime": "#a39c95",
    },
    "graphite_light": {
        "bg": "#f5f6f8",
        "surface": "#ffffff",
        "surface2": "#eceef2",
        "line": "#dfe2e8",
        "text": "#1b1d22",
        "muted": "#596170",
        "accent": "#3b5bdb",
        "accentSoft": "#e3e9fb",
        "accentInk": "#2b45a8",
        "onAccent": "#ffffff",
        "bubbleOut": "#dce4f8",
        # Accepted correction: Graphite Light ok is #ddf3ea.
        "ok": "#ddf3ea",
        "okInk": "#0f6b57",
        "warn": "#fff1d6",
        "warnInk": "#7a4b00",
        "danger": "#b42318",
        "bubbleText": "#1b1d22",
        "bubbleTime": "#596170",
    },
    "graphite_dark": {
        "bg": "#16181c",
        "surface": "#1f2227",
        "surface2": "#2a2e35",
        "line": "#2c3038",
        "text": "#eef0f3",
        "muted": "#9aa1ac",
        "accent": "#8fa6ff",
        "accentSoft": "#26305a",
        "accentInk": "#c5d1ff",
        "onAccent": "#111527",
        "bubbleOut": "#2a3360",
        "ok": "#15332b",
        "okInk": "#8be0cf",
        "warn": "#3a2d16",
        "warnInk": "#ffd28a",
        "danger": "#f97066",
        "bubbleText": "#eef0f3",
        "bubbleTime": "#9aa1ac",
    },
    "warm_amoled": {
        "bg": "#000000",
        "surface": "#121214",
        "surface2": "#1c1c20",
        "line": "#26262b",
        "text": "#f3efea",
        "muted": "#a39c95",
        "accent": "#a894ff",
        "accentSoft": "#2d2750",
        "accentInk": "#cfc4ff",
        "onAccent": "#16131f",
        "bubbleOut": "#2e2952",
        "ok": "#15332b",
        "okInk": "#8be0cf",
        "warn": "#3a2d16",
        "warnInk": "#ffd28a",
        "danger": "#f97066",
        "bubbleText": "#f3efea",
        "bubbleTime": "#a39c95",
    },
}

# Keys that are intentionally emitted with 8-digit #rrggbbaa values.
ALPHA_KEYS = {
    "windowShadowFg", "shadowFg", "slideFadeOutBg", "slideFadeOutShadowFg",
    "scrollBarBg", "scrollBarBgOver", "scrollBg", "scrollBgOver", "radialBg",
    "botKbPrimaryBg", "botKbDangerBg", "botKbSuccessBg", "botKbInlinePrimaryBg",
    "botKbInlineDangerBg", "botKbInlineSuccessBg", "titleShadow", "layerBg",
    "photoCropFadeBg", "photoCropPointFg", "introCoverPlaneTrace",
    "emojiPanHeaderBg", "stickerPreviewBg", "historySendingInvertedIconFg",
    "historyUnreadBarBorder", "historyForwardChooseBg", "historyScrollBarBg",
    "historyScrollBarBgOver", "historyScrollBg", "historyScrollBgOver",
    "msgSelectOverlay", "msgStickerOverlay", "msgInShadow", "msgInShadowSelected",
    "msgOutShadow", "msgOutShadowSelected", "msgDateImgBg", "msgDateImgBgOver",
    "msgDateImgBgSelected", "msgBotKbOverBgAdd", "msgBotKbRippleBg",
    "youtubePlayIconBg", "videoPlayIconBg", "toastBg", "historyToDownShadow",
    "overviewCheckBg", "overviewPhotoSelectOverlay", "mediaviewBg",
    "mediaviewControlBg", "mediaviewCaptionBg", "mediaviewSaveMsgBg",
    "mediaviewPlaybackProgressFg", "mediaviewPlaybackIconRipple",
    "mediaviewPipControlsFg", "mediaviewPipPlaybackActive",
    "mediaviewPipPlaybackInactive", "callBg", "callBgButton", "callIconBg",
    "callIconBgActive", "callAnswerBgOuter", "callMuteRipple", "groupCallLeaveBg",
    "groupCallLeaveBgRipple", "groupCallVideoTextFg", "groupCallVideoSubTextFg",
    "importantTooltipBg", "spellUnderline", "walletTopIconRipple",
    "songCoverOverlayFg", "statisticsChartInactive", "statisticsChartActive",
}

LINE_RE = re.compile(r"^([A-Za-z0-9_]+): (#[0-9a-f]{6}|#[0-9a-f]{8});$")
HEX_RE = re.compile(r"^#[0-9a-f]{6}([0-9a-f]{2})?$")


def load_palette_keys() -> list[str]:
    keys = []
    for raw in KEYS_FILE.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        keys.append(line)
    return keys


def load_generator() -> types.ModuleType:
    """Execute the generator in a throwaway module without writing bytecode."""
    module = types.ModuleType("beygram_theme_generator")
    module.__file__ = str(GENERATOR)
    source = GENERATOR.read_text(encoding="utf-8")
    exec(compile(source, str(GENERATOR), "exec"), module.__dict__)
    return module


_GENERATOR = None


def generator() -> types.ModuleType:
    global _GENERATOR
    if _GENERATOR is None:
        _GENERATOR = load_generator()
    return _GENERATOR


def parse_theme_text(text: str) -> tuple[list[str], dict[str, str]]:
    keys: list[str] = []
    colors: dict[str, str] = {}
    for raw in text.splitlines():
        if not raw:
            continue
        if raw.startswith("//"):
            continue
        match = LINE_RE.match(raw)
        if not match:
            raise AssertionError(f"bad theme line: {raw!r}")
        key, value = match.group(1), match.group(2)
        if key in colors:
            raise AssertionError(f"duplicate theme key: {key}")
        keys.append(key)
        colors[key] = value
    return keys, colors


_THEME_CACHE: dict[str, dict[str, str]] = {}


def theme_colors(theme_id: str) -> dict[str, str]:
    if theme_id not in _THEME_CACHE:
        path = RESOURCES / THEME_FILES[theme_id]
        keys, colors = parse_theme_text(path.read_text(encoding="utf-8"))
        if len(keys) != 587:
            raise AssertionError(f"{path.name}: expected 587 keys, got {len(keys)}")
        _THEME_CACHE[theme_id] = colors
    return _THEME_CACHE[theme_id]


def rgb(color: str) -> tuple[int, int, int]:
    body = color.lstrip("#")[:6]
    return int(body[0:2], 16), int(body[2:4], 16), int(body[4:6], 16)


def luminance(color: str) -> float:
    def linear(channel: int) -> float:
        value = channel / 255.0
        return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4

    r, g, b = rgb(color)
    return 0.2126 * linear(r) + 0.7152 * linear(g) + 0.0722 * linear(b)


def contrast(a: str, b: str) -> float:
    la, lb = luminance(a), luminance(b)
    lighter, darker = max(la, lb), min(la, lb)
    return (lighter + 0.05) / (darker + 0.05)


class PaletteTestBase(unittest.TestCase):
    maxDiff = None

    def assert_contrast(
        self,
        theme_id: str,
        fg: str,
        bg: str,
        minimum: float = 4.5,
    ) -> None:
        colors = theme_colors(theme_id)
        self.assertIn(fg, colors, f"{theme_id}: missing foreground key {fg}")
        self.assertIn(bg, colors, f"{theme_id}: missing background key {bg}")
        ratio = contrast(colors[fg], colors[bg])
        self.assertGreaterEqual(
            ratio,
            minimum,
            f"{theme_id}: {fg} ({colors[fg]}) on {bg} ({colors[bg]}) = "
            f"{ratio:.2f} < {minimum}",
        )


class TestPaletteFilesAndGenerator(PaletteTestBase):
    def test_palette_keys_pin_and_count(self) -> None:
        text = KEYS_FILE.read_text(encoding="utf-8")
        self.assertIn("947266b0ffbc8624c20eac787cf7095fe4927530", text)
        keys = load_palette_keys()
        self.assertEqual(len(keys), 587)
        self.assertEqual(len(set(keys)), 587)
        self.assertIn("windowBg", keys)
        self.assertEqual(keys[0], "windowBg")
        self.assertEqual(keys[-1], "dialogsPollIconFg")

    def test_generated_files_match_generator_and_check_flag(self) -> None:
        module = generator()
        generated = module.generated_files()
        self.assertEqual(len(generated), 5)
        for path, expected in generated.items():
            self.assertTrue(path.exists(), f"missing generated file: {path}")
            self.assertEqual(
                path.read_bytes(),
                expected.encode("utf-8"),
                f"{path.name} is stale; run python3 beygram/theme/generate_theme.py",
            )
        env = dict(os.environ)
        env["PYTHONDONTWRITEBYTECODE"] = "1"
        result = subprocess.run(
            [sys.executable, str(GENERATOR), "--check"],
            cwd=str(REPO_ROOT),
            env=env,
            capture_output=True,
            text=True,
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("OK: 5 generated theme files are up to date", result.stdout)

    def test_theme_files_are_plain_text_with_exact_key_coverage(self) -> None:
        palette_keys = load_palette_keys()
        for theme_id, filename in THEME_FILES.items():
            with self.subTest(theme=theme_id, file=filename):
                path = RESOURCES / filename
                data = path.read_bytes()
                self.assertFalse(data.startswith(b"\xef\xbb\xbf"), "BOM found")
                self.assertNotIn(b"\r", data, "CRLF found")
                self.assertFalse(zipfile.is_zipfile(path), "old zip archive remains")
                self.assertFalse(data.startswith(b"PK\x03\x04"), "old zip magic remains")
                self.assertTrue(data.endswith(b"\n"), "missing final LF")
                text = data.decode("utf-8")
                keys, colors = parse_theme_text(text)
                self.assertEqual(len(keys), 587)
                self.assertEqual(len(set(keys)), 587)
                self.assertEqual(keys, palette_keys, "keys must be in canonical order")
                self.assertEqual(set(colors), set(palette_keys))
                for key, value in colors.items():
                    self.assertRegex(value, HEX_RE, f"{filename}: {key}={value}")
                    self.assertEqual(value, value.lower(), f"{filename}: {key} not lowercase")
                alpha_keys = {k for k, v in colors.items() if len(v) == 9}
                self.assertEqual(alpha_keys, ALPHA_KEYS, f"{filename}: alpha key set changed")
                for key in ALPHA_KEYS:
                    alpha = int(colors[key][7:9], 16)
                    self.assertGreater(alpha, 0, f"{filename}: {key} alpha=0")
                    self.assertLess(alpha, 255, f"{filename}: {key} alpha=255")
                # Tokens exposed through structural keys must be opaque.
                for opaque_key in (
                    "windowBg", "windowFg", "windowBgActive", "windowFgActive",
                    "dialogsBg", "dialogsBgActive", "msgInBg", "msgOutBg",
                    "msgInBgSelected", "msgOutBgSelected", "activeButtonBg",
                    "activeButtonFg", "topBarBg", "historyComposeAreaBg",
                    "msgServiceBg", "msgServiceBgSelected", "historySendIconFg",
                ):
                    self.assertEqual(len(colors[opaque_key]), 7, opaque_key)

    def test_old_binary_themes_replaced_and_new_themes_text(self) -> None:
        for filename in (
            "day-blue.tdesktop-theme",
            "night.tdesktop-theme",
            "night-green.tdesktop-theme",
            "beygram-warm-light.tdesktop-theme",
            "beygram-warm-amoled.tdesktop-theme",
        ):
            path = RESOURCES / filename
            self.assertTrue(path.exists(), filename)
            self.assertFalse(zipfile.is_zipfile(path), f"{filename} still a zip")
            self.assertTrue(path.read_bytes().startswith(b"// BeyGram"), filename)

    def test_qrc_theme_entries_exist(self) -> None:
        self.assertTrue(QRC_FILE.exists())
        tree = ElementTree.parse(QRC_FILE)
        entries = {}
        for element in tree.getroot().iter("file"):
            alias = element.attrib.get("alias")
            if alias and alias.endswith(".tdesktop-theme"):
                entries[alias] = (element.text or "").strip()
        for alias, target in {
            "day-blue.tdesktop-theme": "../../day-blue.tdesktop-theme",
            "night.tdesktop-theme": "../../night.tdesktop-theme",
            "night-green.tdesktop-theme": "../../night-green.tdesktop-theme",
            "beygram-warm-light.tdesktop-theme": "../../beygram-warm-light.tdesktop-theme",
            "beygram-warm-amoled.tdesktop-theme": "../../beygram-warm-amoled.tdesktop-theme",
        }.items():
            self.assertIn(alias, entries, f"missing qrc alias {alias}")
            self.assertEqual(entries[alias], target, alias)
            self.assertTrue((QRC_FILE.parent / target).resolve().exists(), target)


class TestTokensAndStructure(PaletteTestBase):
    def test_hardcoded_token_parity_guard(self) -> None:
        module = generator()
        self.assertEqual(set(module.THEMES), set(EXPECTED_TOKENS))
        for theme_id, expected in EXPECTED_TOKENS.items():
            with self.subTest(theme=theme_id):
                actual = module.THEMES[theme_id]
                self.assertEqual(set(actual), set(expected), theme_id)
                for token, value in expected.items():
                    self.assertEqual(actual[token], value, f"{theme_id}.{token}")
                self.assertEqual(actual["bubbleText"], actual["text"])
                self.assertEqual(actual["bubbleTime"], actual["muted"])
        self.assertEqual(EXPECTED_TOKENS["graphite_light"]["ok"], "#ddf3ea")
        self.assertEqual(EXPECTED_TOKENS["warm_light"]["ok"], "#ddf5ec")
        self.assertEqual(EXPECTED_TOKENS["warm_amoled"]["bg"], "#000000")
        self.assertEqual(EXPECTED_TOKENS["warm_amoled"]["surface"], "#121214")
        self.assertEqual(EXPECTED_TOKENS["warm_amoled"]["surface2"], "#1c1c20")
        self.assertEqual(EXPECTED_TOKENS["warm_amoled"]["line"], "#26262b")

    def test_structural_roles_per_theme(self) -> None:
        for theme_id in THEME_FILES:
            t = EXPECTED_TOKENS[theme_id]
            c = theme_colors(theme_id)
            with self.subTest(theme=theme_id):
                # Canvas / surfaces.
                self.assertEqual(c["windowBg"], t["bg"])
                self.assertEqual(c["dialogsBg"], t["surface"])
                self.assertEqual(c["topBarBg"], c["windowBg"])
                self.assertEqual(c["historyComposeAreaBg"], c["windowBg"])
                self.assertEqual(c["historyPinnedBg"], c["windowBg"])
                self.assertEqual(c["historyReplyBg"], c["windowBg"])
                self.assertEqual(c["historyComposeButtonBg"], c["windowBg"])
                self.assertEqual(c["introBg"], c["windowBg"])
                self.assertEqual(c["windowBgOver"], t["surface2"])
                self.assertEqual(c["windowBgRipple"], t["line"])
                self.assertEqual(c["dialogsBgOver"], t["surface2"])
                self.assertEqual(c["contactsBgOver"], t["surface2"])
                self.assertEqual(c["menuBgOver"], t["surface2"])
                for key in (
                    "menuBg", "boxBg", "contactsBg", "emojiPanBg",
                    "mediaPlayerBg", "mediaviewFileBg", "notificationBg",
                    "mainMenuBg",
                ):
                    self.assertEqual(c[key], t["surface"], key)
                self.assertEqual(c["msgInBg"], t["surface"])
                self.assertEqual(c["msgOutBg"], t["bubbleOut"])
                self.assertEqual(c["historyTextInFg"], t["bubbleText"])
                self.assertEqual(c["historyTextInFgSelected"], t["bubbleText"])
                self.assertEqual(c["historyTextOutFg"], t["bubbleText"])
                self.assertEqual(c["historyTextOutFgSelected"], t["bubbleText"])
                self.assertEqual(c["msgInDateFg"], t["bubbleTime"])
                self.assertEqual(c["msgInDateFgSelected"], t["bubbleTime"])
                self.assertEqual(c["msgOutDateFg"], t["bubbleTime"])
                self.assertEqual(c["msgOutDateFgSelected"], t["bubbleTime"])
                self.assertEqual(c["msgServiceFg"], t["text"])
                self.assertEqual(c["msgServiceBg"], t["surface2"])
                self.assertEqual(c["msgServiceBgSelected"], t["accentSoft"])
                # Accent and selected rows.
                self.assertEqual(c["dialogsBgActive"], t["accentSoft"])
                self.assertEqual(c["windowBgActive"], t["accent"])
                self.assertEqual(c["windowFgActive"], t["onAccent"])
                self.assertEqual(c["activeButtonBg"], t["accent"])
                self.assertEqual(c["activeButtonFg"], t["onAccent"])
                self.assertEqual(c["historyOutIconFg"], t["accent"])
                self.assertEqual(c["historySendIconFg"], t["accent"])
                self.assertEqual(c["msgInReplyBarColor"], t["accent"])
                self.assertEqual(c["msgOutReplyBarColor"], t["accent"])
                self.assertEqual(c["dialogsUnreadBg"], t["accent"])
                self.assertEqual(c["dialogsUnreadFg"], t["onAccent"])
                self.assertEqual(c["dialogsUnreadBgActive"], t["accent"])
                self.assertEqual(c["dialogsUnreadFgActive"], t["onAccent"])
                self.assertEqual(c["dialogsNameFgActive"], t["text"])
                self.assertEqual(c["dialogsTextFgActive"], t["text"])
                self.assertEqual(c["dialogsDateFgActive"], t["muted"])
                self.assertEqual(c["dialogsTextFgServiceActive"], t["accentInk"])
                self.assertEqual(c["msgInBgSelected"], t["accentSoft"])
                self.assertNotEqual(c["msgOutBgSelected"], c["msgOutBg"])
                self.assertNotEqual(c["msgOutBgSelected"], c["msgInBgSelected"])
                # Text / status roles.
                self.assertEqual(c["windowFg"], t["text"])
                self.assertEqual(c["windowBoldFg"], t["text"])
                self.assertEqual(c["windowSubTextFg"], t["muted"])
                self.assertEqual(c["windowActiveTextFg"], t["accentInk"])
                self.assertEqual(c["historyLinkInFg"], t["accentInk"])
                self.assertEqual(c["historyLinkOutFg"], t["accentInk"])
                self.assertEqual(c["dialogsNameFg"], t["text"])
                self.assertEqual(c["dialogsTextFg"], t["muted"])
                self.assertEqual(c["dialogsDateFg"], t["muted"])
                self.assertEqual(c["dialogsTextFgService"], t["accentInk"])
                self.assertEqual(c["boxTextFg"], t["text"])
                self.assertEqual(c["boxTitleFg"], t["text"])
                self.assertEqual(c["boxTextFgGood"], t["okInk"])
                self.assertEqual(c["boxTextFgError"], t["danger"])
                self.assertEqual(c["trayCounterBg"], t["danger"])
                self.assertEqual(c["trayCounterFg"], t["onAccent"])
                self.assertEqual(c["placeholderFg"], t["muted"])
                self.assertEqual(c["historyComposeAreaFg"], t["text"])
                self.assertEqual(c["dialogsUnreadBgMuted"], t["muted"])

    def test_amoled_keeps_warm_dark_role_tokens(self) -> None:
        dark = theme_colors("warm_dark")
        amoled = theme_colors("warm_amoled")
        self.assertEqual(amoled["windowBg"], "#000000")
        self.assertEqual(amoled["dialogsBg"], "#121214")
        self.assertEqual(amoled["windowBgOver"], "#1c1c20")
        self.assertEqual(amoled["windowBgRipple"], "#26262b")
        for key in (
            "windowFg", "windowFgActive", "windowBgActive", "dialogsBgActive",
            "dialogsNameFgActive", "dialogsTextFgActive", "dialogsDateFgActive",
            "activeButtonBg", "activeButtonFg", "msgOutBg", "msgOutBgSelected",
            "historyLinkInFg", "msgServiceFg", "historySendIconFg",
            "dialogsUnreadBg", "dialogsUnreadFg",
        ):
            self.assertEqual(amoled[key], dark[key], key)


class TestContrast(PaletteTestBase):
    def test_window_and_dialog_contrast(self) -> None:
        for theme_id in THEME_FILES:
            with self.subTest(theme=theme_id):
                for fg in ("windowFg", "windowBoldFg", "windowSubTextFg"):
                    self.assert_contrast(theme_id, fg, "windowBg", 4.5)
                for bg in ("dialogsBg", "dialogsBgOver"):
                    for fg in (
                        "dialogsNameFg", "dialogsTextFg", "dialogsDateFg",
                        "dialogsTextFgService", "dialogsDraftFg",
                    ):
                        self.assert_contrast(theme_id, fg, bg, 4.5)
                for fg in (
                    "dialogsNameFgActive", "dialogsTextFgActive",
                    "dialogsDateFgActive", "dialogsTextFgServiceActive",
                    "dialogsDraftFgActive",
                ):
                    self.assert_contrast(theme_id, fg, "dialogsBgActive", 4.5)
                for bg in (
                    "dialogsUnreadBg", "dialogsUnreadBgMuted",
                    "dialogsUnreadBgActive",
                ):
                    self.assert_contrast(theme_id, "dialogsUnreadFg", bg, 4.5)
                self.assert_contrast(
                    theme_id, "dialogsUnreadFgActive", "dialogsUnreadBgActive", 4.5
                )

    def test_bubble_contrast(self) -> None:
        for theme_id in THEME_FILES:
            with self.subTest(theme=theme_id):
                for bg in ("msgInBg", "msgInBgSelected"):
                    for fg in (
                        "historyTextInFg", "historyTextInFgSelected",
                        "msgInServiceFg", "msgInServiceFgSelected",
                        "msgInDateFg", "msgInDateFgSelected",
                        "historyLinkInFg", "historyLinkInFgSelected",
                        "mediaInFg",
                    ):
                        self.assert_contrast(theme_id, fg, bg, 4.5)
                for bg in ("msgOutBg", "msgOutBgSelected"):
                    for fg in (
                        "historyTextOutFg", "historyTextOutFgSelected",
                        "msgOutServiceFg", "msgOutServiceFgSelected",
                        "msgOutDateFg", "msgOutDateFgSelected",
                        "historyLinkOutFg", "historyLinkOutFgSelected",
                        "mediaOutFg",
                    ):
                        self.assert_contrast(theme_id, fg, bg, 4.5)
                # Selected bubble variants explicitly against selected backgrounds.
                self.assert_contrast(
                    theme_id, "historyTextInFgSelected", "msgInBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "historyTextOutFgSelected", "msgOutBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "msgInDateFgSelected", "msgInBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "msgOutDateFgSelected", "msgOutBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "msgInServiceFgSelected", "msgInBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "msgOutServiceFgSelected", "msgOutBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "historyLinkInFgSelected", "msgInBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "historyLinkOutFgSelected", "msgOutBgSelected", 4.5
                )

    def test_controls_and_services_contrast(self) -> None:
        for theme_id in THEME_FILES:
            with self.subTest(theme=theme_id):
                for fg in (
                    "boxTextFg", "boxTitleFg", "boxTextFgGood",
                    "boxTextFgError", "boxTitleAdditionalFg", "boxTitleCloseFg",
                ):
                    self.assert_contrast(theme_id, fg, "boxBg", 4.5)
                for fg in ("activeButtonFg", "activeButtonFgOver"):
                    for bg in ("activeButtonBg", "activeButtonBgOver"):
                        self.assert_contrast(theme_id, fg, bg, 4.5)
                for fg in ("lightButtonFg", "lightButtonFgOver"):
                    for bg in ("lightButtonBg", "lightButtonBgOver"):
                        self.assert_contrast(theme_id, fg, bg, 4.5)
                for fg in ("attentionButtonFg", "attentionButtonFgOver"):
                    for bg in (
                        "attentionButtonBgOver", "attentionButtonBgRipple",
                    ):
                        self.assert_contrast(theme_id, fg, bg, 4.5)
                self.assert_contrast(theme_id, "trayCounterFg", "trayCounterBg", 4.5)
                self.assert_contrast(theme_id, "trayCounterFg", "trayCounterBgMute", 4.5)
                for fg in (
                    "historyComposeAreaFg", "historyComposeAreaFgService",
                    "placeholderFg", "placeholderFgActive", "historyComposeIconFg",
                ):
                    self.assert_contrast(theme_id, fg, "historyComposeAreaBg", 4.5)
                self.assert_contrast(theme_id, "msgServiceFg", "msgServiceBg", 4.5)
                self.assert_contrast(
                    theme_id, "msgServiceFg", "msgServiceBgSelected", 4.5
                )
                self.assert_contrast(
                    theme_id, "historyUnreadBarFg", "historyUnreadBarBg", 4.5
                )
                self.assert_contrast(theme_id, "callBarFg", "callBarBg", 4.5)
                self.assert_contrast(theme_id, "callBarFg", "callBarBgMuted", 4.5)

    def test_accent_and_border_contrast_at_least_three(self) -> None:
        for theme_id in THEME_FILES:
            with self.subTest(theme=theme_id):
                self.assert_contrast(theme_id, "activeButtonBg", "windowBg", 3.0)
                self.assert_contrast(theme_id, "windowBgActive", "windowBg", 3.0)
                for fg in (
                    "historySendIconFg", "historySendIconFgOver",
                    "historyReplyIconFg",
                ):
                    self.assert_contrast(theme_id, fg, "historyComposeAreaBg", 3.0)
                self.assert_contrast(theme_id, "historyOutIconFg", "msgOutBg", 3.0)
                self.assert_contrast(
                    theme_id, "historyOutIconFgSelected", "msgOutBgSelected", 3.0
                )
                for bg in ("dialogsBg", "dialogsBgOver"):
                    self.assert_contrast(theme_id, "dialogsUnreadBg", bg, 3.0)
                for bg in ("msgInBg", "msgInBgSelected"):
                    self.assert_contrast(theme_id, "msgInReplyBarColor", bg, 3.0)
                    self.assert_contrast(theme_id, "msgImgReplyBarColor", bg, 3.0)
                for bg in ("msgOutBg", "msgOutBgSelected"):
                    self.assert_contrast(theme_id, "msgOutReplyBarColor", bg, 3.0)

    def test_peer_avatar_settings_and_file_contrast(self) -> None:
        for theme_id in THEME_FILES:
            with self.subTest(theme=theme_id):
                for slot in range(1, 9):
                    for bg in (
                        "msgInBg", "msgOutBg", "msgInBgSelected",
                        "msgOutBgSelected",
                    ):
                        self.assert_contrast(
                            theme_id, f"historyPeer{slot}NameFg", bg, 4.5
                        )
                        self.assert_contrast(
                            theme_id, f"historyPeer{slot}NameFgSelected", bg, 4.5
                        )
                    for key in (
                        f"historyPeer{slot}UserpicBg",
                        f"historyPeer{slot}UserpicBg2",
                    ):
                        self.assert_contrast(
                            theme_id, "historyPeerUserpicFg", key, 3.0
                        )
                for key in (
                    "historyPeerSavedMessagesBg", "historyPeerSavedMessagesBg2",
                    "historyPeerArchiveUserpicBg",
                ):
                    self.assert_contrast(theme_id, "historyPeerUserpicFg", key, 3.0)
                for key in (
                    "settingsIconBg1", "settingsIconBg2", "settingsIconBg3",
                    "settingsIconBg4", "settingsIconBg5", "settingsIconBg6",
                    "settingsIconBg8", "settingsIconBgArchive",
                ):
                    self.assert_contrast(theme_id, "settingsIconFg", key, 4.5)
                for slot in range(1, 5):
                    for suffix in ("", "Dark", "Over", "Selected"):
                        self.assert_contrast(
                            theme_id,
                            "historyFileThumbIconFg",
                            f"msgFile{slot}Bg{suffix}",
                            4.5,
                        )
                for fg, bg in (
                    ("historyFileInIconFg", "msgFileInBg"),
                    ("historyFileInIconFgSelected", "msgFileInBgSelected"),
                    ("historyFileInRadialFg", "msgFileInBg"),
                    ("historyFileInRadialFgSelected", "msgFileInBgSelected"),
                    ("historyFileOutIconFg", "msgFileOutBg"),
                    ("historyFileOutIconFgSelected", "msgFileOutBgSelected"),
                    ("historyFileOutRadialFg", "msgFileOutBg"),
                    ("historyFileOutRadialFgSelected", "msgFileOutBgSelected"),
                ):
                    self.assert_contrast(theme_id, fg, bg, 4.5)

    def test_media_call_wallet_and_sidebar_contrast(self) -> None:
        for theme_id in THEME_FILES:
            with self.subTest(theme=theme_id):
                for fg in ("mediaPlayerActiveFg", "mediaPlayerInactiveFg"):
                    self.assert_contrast(theme_id, fg, "mediaPlayerBg", 4.5)
                for fg in (
                    "mediaviewFileNameFg", "mediaviewFileSizeFg",
                    "mediaviewFileExtFg",
                ):
                    self.assert_contrast(theme_id, fg, "mediaviewFileBg", 4.5)
                for bg in ("mediaviewMenuBg", "mediaviewMenuBgOver"):
                    self.assert_contrast(theme_id, "mediaviewMenuFg", bg, 4.5)
                self.assert_contrast(
                    theme_id, "mediaviewControlFg", "mediaviewControlBg", 4.5
                )
                self.assert_contrast(
                    theme_id, "mediaviewCaptionFg", "mediaviewCaptionBg", 4.5
                )
                self.assert_contrast(
                    theme_id, "mediaviewTextLinkFg", "mediaviewBg", 4.5
                )
                self.assert_contrast(
                    theme_id, "importantTooltipFg", "importantTooltipBg", 4.5
                )
                self.assert_contrast(
                    theme_id, "importantTooltipFgLink", "importantTooltipBg", 4.5
                )
                for fg in ("callNameFg", "callStatusFg"):
                    self.assert_contrast(theme_id, fg, "callBgOpaque", 4.5)
                self.assertGreaterEqual(
                    contrast(theme_colors(theme_id)["callAnswerBg"], "#ffffff"),
                    4.5,
                )
                self.assertGreaterEqual(
                    contrast(theme_colors(theme_id)["callHangupBg"], "#ffffff"),
                    4.5,
                )
                self.assert_contrast(
                    theme_id, "callIconFgActive", "callIconBgActive", 4.5
                )
                for bg in ("groupCallMembersBg", "groupCallMembersBgOver"):
                    self.assert_contrast(theme_id, "groupCallMembersFg", bg, 4.5)
                    for fg in (
                        "groupCallMemberActiveIcon",
                        "groupCallMemberInactiveIcon",
                        "groupCallMemberMutedIcon",
                        "groupCallMemberNotJoinedStatus",
                        "groupCallMemberActiveStatus",
                        "groupCallMemberInactiveStatus",
                    ):
                        self.assert_contrast(theme_id, fg, bg, 4.5)
                for bg in (
                    "groupCallBg", "groupCallMenuBg", "groupCallMenuBgOver",
                ):
                    self.assert_contrast(theme_id, "groupCallActiveFg", bg, 4.5)
                for fg in (
                    "walletBalanceFg", "walletSubBalanceFg",
                    "walletTopLabelFg", "walletTopIconFg",
                ):
                    self.assert_contrast(theme_id, fg, "walletTopBg", 4.5)
                self.assert_contrast(theme_id, "sideBarTextFg", "sideBarBg", 4.5)
                self.assert_contrast(
                    theme_id, "sideBarTextFgActive", "sideBarBgActive", 4.5
                )
                self.assert_contrast(theme_id, "sideBarIconFg", "sideBarBg", 4.5)
                self.assert_contrast(
                    theme_id, "sideBarIconFgActive", "sideBarBgActive", 4.5
                )
                for bg in (
                    "sideBarBadgeBg", "sideBarBadgeBgActive",
                    "sideBarBadgeBgMuted", "sideBarBadgeBgMutedActive",
                ):
                    self.assert_contrast(theme_id, "sideBarBadgeFg", bg, 4.5)
                for bg in (
                    "premiumButtonBg1", "premiumButtonBg2", "premiumButtonBg3",
                ):
                    self.assert_contrast(theme_id, "premiumButtonFg", bg, 4.5)
                for bg in ("creditsBg1", "creditsBg2", "creditsBg3"):
                    self.assert_contrast(theme_id, "creditsFg", bg, 4.5)
                for bg in ("outdateSoonBg", "outdatedBg"):
                    self.assert_contrast(theme_id, "outdatedFg", bg, 4.5)
                self.assert_contrast(
                    theme_id, "searchedTextMatchFg", "searchedTextMatchBg", 4.5
                )
                self.assert_contrast(
                    theme_id, "searchedTextCurrentMatchFg",
                    "searchedTextCurrentMatchBg", 4.5,
                )
                self.assert_contrast(
                    theme_id, "titleButtonCloseFgOver",
                    "titleButtonCloseBgOver", 4.5,
                )
                self.assert_contrast(
                    theme_id, "stickerPanDeleteFg", "stickerPanDeleteBg", 4.5
                )


class TestSemanticsAndAlpha(PaletteTestBase):
    def test_selected_rows_and_bubbles_are_semantically_soft_selection(self) -> None:
        for theme_id in THEME_FILES:
            t = EXPECTED_TOKENS[theme_id]
            c = theme_colors(theme_id)
            with self.subTest(theme=theme_id):
                # Selected row: soft accent fill, not saturated accent.
                self.assertEqual(c["dialogsBgActive"], t["accentSoft"])
                self.assertNotEqual(c["dialogsBgActive"], t["accent"])
                self.assertEqual(c["dialogsNameFgActive"], t["text"])
                self.assertEqual(c["dialogsTextFgActive"], t["text"])
                self.assertEqual(c["dialogsDateFgActive"], t["muted"])
                self.assertEqual(c["dialogsTextFgServiceActive"], t["accentInk"])
                # Selected bubbles differ from normal bubbles and stay opaque.
                self.assertNotEqual(c["msgInBgSelected"], c["msgInBg"])
                self.assertNotEqual(c["msgOutBgSelected"], c["msgOutBg"])
                self.assertEqual(len(c["msgInBgSelected"]), 7)
                self.assertEqual(len(c["msgOutBgSelected"]), 7)
                # Incoming selected uses the soft accent surface.
                self.assertEqual(c["msgInBgSelected"], t["accentSoft"])
                # Status/service messages use opaque pill colors.
                self.assertEqual(len(c["msgServiceBg"]), 7)
                self.assertEqual(len(c["msgServiceBgSelected"]), 7)

    def test_shadow_overlay_and_alpha_keys(self) -> None:
        for theme_id in THEME_FILES:
            c = theme_colors(theme_id)
            dark = theme_id in DARK_THEMES
            with self.subTest(theme=theme_id):
                expected_shadow = "#00000040" if dark else "#00000018"
                self.assertEqual(c["shadowFg"], expected_shadow)
                self.assertEqual(c["windowShadowFg"], expected_shadow)
                self.assertTrue(c["windowShadowFg"].startswith("#000000"))
                self.assertEqual(c["layerBg"], "#0000007f")
                for key in (
                    "shadowFg", "windowShadowFg", "slideFadeOutBg",
                    "slideFadeOutShadowFg",
                ):
                    self.assertRegex(c[key], r"^#[0-9a-f]{8}$")
                for key in ("mediaviewBg", "mediaviewControlBg", "mediaviewCaptionBg"):
                    self.assertRegex(c[key], r"^#[0-9a-f]{8}$", key)
                    self.assertTrue(c[key].startswith("#000000"), key)
                self.assertRegex(c["mediaviewBg"], r"^#000000[0-9a-f]{2}$")
                self.assertGreaterEqual(int(c["mediaviewBg"][7:9], 16), 0x99)
                for key in (
                    "msgInShadow", "msgInShadowSelected",
                    "msgOutShadow", "msgOutShadowSelected",
                ):
                    self.assertRegex(c[key], r"^#[0-9a-f]{8}$", key)
                    self.assertTrue(c[key].startswith("#000000"), key)
                    alpha = int(c[key][7:9], 16)
                    self.assertLessEqual(alpha, 0x40, f"{key} should stay subtle")
                for key in ("msgSelectOverlay", "msgStickerOverlay"):
                    self.assertRegex(c[key], r"^#[0-9a-f]{8}$", key)
                for key in ("toastBg", "callBg", "callIconBg", "callIconBgActive"):
                    self.assertRegex(c[key], r"^#[0-9a-f]{8}$", key)
                self.assertTrue(c["photoCropPointFg"].startswith("#ffffff"))
                self.assertRegex(c["photoCropPointFg"], r"^#ffffff[0-9a-f]{2}$")
                # Overlay loaders and the legacy sticker delete cross stay
                # light-on-dark regardless of the dark theme's ink onAccent.
                self.assertEqual(c["radialFg"], "#ffffff")
                self.assertTrue(c["radialBg"].startswith("#000000"))
                self.assertEqual(c["stickerPanDeleteBg"], "#000000")
                self.assertEqual(c["stickerPanDeleteFg"], "#ffffff")
                # The login cover logo is a white mask on the accent
                # gradient in every preset; dark surfaces must not turn it
                # into an unreadable dark square.
                self.assertEqual(c["introCoverPlaneTop"], "#ffffff")
                self.assertNotEqual(
                    c["introCoverIconsFg"], c["introCoverTopBg"]
                )

    def test_dark_and_light_shadows_are_dark_translucent_neutrals(self) -> None:
        for theme_id in THEME_FILES:
            c = theme_colors(theme_id)
            with self.subTest(theme=theme_id):
                dark = theme_id in DARK_THEMES
                expected_alpha = 0x40 if dark else 0x18
                self.assertEqual(int(c["shadowFg"][7:9], 16), expected_alpha)
                self.assertEqual(int(c["layerBg"][7:9], 16), 0x7f)
                self.assertEqual(c["layerBg"][:7], "#000000")
                self.assertEqual(c["windowShadowFg"][:7], "#000000")


if __name__ == "__main__":
    unittest.main()
