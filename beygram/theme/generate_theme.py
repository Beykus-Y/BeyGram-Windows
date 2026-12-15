#!/usr/bin/env python3
"""Deterministic generator for BeyGram Desktop colour schemes.

Pure Python 3 standard library. Reads beygram/theme/palette_keys.txt (pinned
to Telegram/lib_ui/ui/colors.palette) and writes the five BeyGram Desktop
.tdesktop-theme plain-text colour schemes. No network, submodules or build
tools are needed.

Usage:
    python3 beygram/theme/generate_theme.py          # regenerate files
    python3 beygram/theme/generate_theme.py --check  # verify, never write
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parent.parent
KEYS_FILE = HERE / "palette_keys.txt"
RESOURCES_DIR = REPO_ROOT / "Telegram" / "Resources"

# Filename -> theme id. Existing bundled resources are replaced with plain
# text colour schemes; the two BeyGram presets are new.
THEME_FILES = {
    "day-blue.tdesktop-theme": "graphite_light",
    "night.tdesktop-theme": "warm_dark",
    "night-green.tdesktop-theme": "graphite_dark",
    "beygram-warm-light.tdesktop-theme": "warm_light",
    "beygram-warm-amoled.tdesktop-theme": "warm_amoled",
}

THEME_TITLES = {
    "warm_light": "BeyGram Warm Light",
    "warm_dark": "BeyGram Warm Dark",
    "graphite_light": "BeyGram Graphite Light",
    "graphite_dark": "BeyGram Graphite Dark",
    "warm_amoled": "BeyGram Warm AMOLED",
}

# Accepted BeyGram Android token values (Color.kt).
DARK_THEMES = {"warm_dark", "graphite_dark", "warm_amoled"}

WARM_LIGHT = {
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
}

WARM_DARK = {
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
}

GRAPHITE_LIGHT = {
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
    "ok": "#ddf3ea",
    "okInk": "#0f6b57",
    "warn": "#fff1d6",
    "warnInk": "#7a4b00",
    "danger": "#b42318",
    "bubbleText": "#1b1d22",
    "bubbleTime": "#596170",
}

GRAPHITE_DARK = {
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
}

WARM_AMOLED = {**WARM_DARK, "bg": "#000000", "surface": "#121214", "surface2": "#1c1c20", "line": "#26262b"}

THEMES = {
    "warm_light": WARM_LIGHT,
    "warm_dark": WARM_DARK,
    "graphite_light": GRAPHITE_LIGHT,
    "graphite_dark": GRAPHITE_DARK,
    "warm_amoled": WARM_AMOLED,
}

# AvatarPalette from Android Color.kt, extended by two harmonious hues for
# Telegram's peer slots 7 and 8.
AVATAR_PALETTE = (
    "#c2593f",
    "#5b4bc4",
    "#2f8a7b",
    "#a9731d",
    "#3a78c2",
    "#b0476e",
    "#5f7a32",
    "#b85c26",
)

WHITE = "#ffffff"
BLACK = "#000000"


# ---------------------------------------------------------------------------
# Colour helpers (all values are lowercase #rrggbb or #rrggbbaa strings)
# ---------------------------------------------------------------------------

def _rgb(color: str) -> tuple[int, int, int]:
    body = color.lstrip("#")
    if len(body) not in (6, 8):
        raise ValueError(f"not a colour: {color!r}")
    return int(body[0:2], 16), int(body[2:4], 16), int(body[4:6], 16)


def _rgb_hex(r: int, g: int, b: int) -> str:
    return "#{:02x}{:02x}{:02x}".format(
        max(0, min(255, int(round(r)))),
        max(0, min(255, int(round(g)))),
        max(0, min(255, int(round(b)))),
    )


def normalize(color: str) -> str:
    body = color.lstrip("#").lower()
    if len(body) == 6:
        return "#" + body
    if len(body) == 8:
        return "#" + (body[:6] if body[6:] == "ff" else body)
    raise ValueError(f"not a colour: {color!r}")


def alpha(color: str, a: int) -> str:
    """Return #rrggbbaa for 0 <= a < 255, or opaque #rrggbb for 255."""
    r, g, b = _rgb(color)
    if not 0 <= a <= 255:
        raise ValueError(f"bad alpha: {a}")
    if a == 255:
        return _rgb_hex(r, g, b)
    return _rgb_hex(r, g, b) + f"{a:02x}"


def mix(a: str, b: str, t: float) -> str:
    """Linear sRGB blend of a toward b by t (0..1)."""
    if not 0.0 <= t <= 1.0:
        raise ValueError(f"bad blend fraction: {t}")
    ar, ag, ab = _rgb(a)
    br, bg, bb = _rgb(b)
    return _rgb_hex(
        ar + (br - ar) * t,
        ag + (bg - ag) * t,
        ab + (bb - ab) * t,
    )


def _channel_linear(c: int) -> float:
    value = c / 255.0
    return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4


def luminance(color: str) -> float:
    r, g, b = _rgb(color)
    return (
        0.2126 * _channel_linear(r)
        + 0.7152 * _channel_linear(g)
        + 0.0722 * _channel_linear(b)
    )


def contrast(a: str, b: str) -> float:
    la, lb = luminance(a), luminance(b)
    lighter, darker = max(la, lb), min(la, lb)
    return (lighter + 0.05) / (darker + 0.05)


def best_on(background: str) -> str:
    """Readable black or white ink for an opaque background."""
    return WHITE if contrast(WHITE, background) >= contrast(BLACK, background) else BLACK


def ensure_contrast(color: str, background: str, target: float, toward: str) -> str:
    """Blend color toward `toward` in 5% steps until it reads on background."""
    if contrast(color, background) >= target:
        return normalize(color)
    for step in range(1, 21):
        candidate = mix(color, toward, step / 20.0)
        if contrast(candidate, background) >= target:
            return candidate
    return normalize(toward)


def ensure_contrast_all(color: str, backgrounds: list[str], target: float, toward: str) -> str:
    if all(contrast(color, bg) >= target for bg in backgrounds):
        return normalize(color)
    for step in range(1, 21):
        candidate = mix(color, toward, step / 20.0)
        if all(contrast(candidate, bg) >= target for bg in backgrounds):
            return candidate
    return normalize(toward)


def _load_keys() -> list[str]:
    keys: list[str] = []
    for raw in KEYS_FILE.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        keys.append(line)
    if len(keys) != len(set(keys)):
        raise RuntimeError("palette_keys.txt contains duplicate keys")
    if len(keys) != 587:
        raise RuntimeError(f"expected 587 palette keys, found {len(keys)}")
    return keys


def build_colors(theme_id: str) -> dict[str, str]:
    """Return every palette key mapped explicitly for one theme."""
    tokens = THEMES[theme_id]
    bg = tokens["bg"]
    surface = tokens["surface"]
    surface2 = tokens["surface2"]
    line = tokens["line"]
    text = tokens["text"]
    muted = tokens["muted"]
    accent = tokens["accent"]
    accent_soft = tokens["accentSoft"]
    accent_ink = tokens["accentInk"]
    on_accent = tokens["onAccent"]
    bubble_out = tokens["bubbleOut"]
    ok = tokens["ok"]
    ok_ink = tokens["okInk"]
    warn = tokens["warn"]
    warn_ink = tokens["warnInk"]
    danger = tokens["danger"]
    bubble_text = tokens["bubbleText"]
    bubble_time = tokens["bubbleTime"]
    dark = theme_id in DARK_THEMES

    # Shared derived roles.
    disabled = mix(muted, bg, 0.45)
    muted_over = mix(muted, text, 0.35)
    hover = surface2
    ripple = line
    outlined_hover = mix(accent, text, 0.10)
    outlined_ripple = mix(accent, text, 0.18)
    light_button_hover = surface2
    attention_bg_over = mix(danger, surface, 0.88)
    attention_bg_ripple = mix(attention_bg_over, surface, 0.35)
    shadow = "#00000040" if dark else "#00000018"
    scroll_fg = alpha(text, 0x4d)
    scroll_fg_over = alpha(text, 0x73)
    scroll_bg = alpha(text, 0x1a)
    scroll_bg_over = alpha(text, 0x2e)
    dialog_text = text
    dialog_sub = muted
    dialog_service = accent_ink
    dialog_draft = ensure_contrast(danger, accent_soft, 4.5, text)
    dialog_draft_selected = dialog_draft
    search_current_bg = mix(warn, accent_soft, 0.5)
    search_current_fg = ensure_contrast(warn_ink, search_current_bg, 4.5, text)

    # Bubbles. Incoming selected uses the soft accent fill; outgoing selected
    # blends the outgoing bubble toward accentSoft and keeps text/time >= 4.5.
    msg_in_bg = surface
    msg_in_bg_selected = accent_soft
    msg_out_bg = bubble_out
    msg_out_bg_selected = mix(bubble_out, accent_soft, 0.5)
    bubble_texts = [text, bubble_text]
    link_ink = accent_ink
    service_ink = accent_ink

    # Update/notification surfaces that sit over arbitrary media.
    toast_base = mix(bg, BLACK, 0.82)
    toast_bg = alpha(toast_base, 0xe6)
    toast_fg = WHITE
    media_link = ensure_contrast(accent, toast_base, 4.5, WHITE)

    # Calls use a dark surface derived from the theme background.
    call_bg_opaque = mix(bg, BLACK, 0.78)
    call_bg = alpha(call_bg_opaque, 0xf2)
    call_bg_button = alpha(mix(call_bg_opaque, surface, 0.15), 0x7f)
    call_icon_bg = alpha(WHITE, 0x1f)
    call_icon_bg_active = alpha(WHITE, 0xe5)
    call_icon_fg_active = mix(BLACK, accent, 0.10)
    call_icon_active_ripple = mix(WHITE, line, 0.35)
    call_status = ensure_contrast(muted, call_bg_opaque, 4.5, WHITE)
    call_answer_bg = ensure_contrast(ok_ink, WHITE, 4.5, BLACK)
    call_answer_ripple = mix(call_answer_bg, BLACK, 0.15)
    call_hangup_bg = ensure_contrast(danger, WHITE, 4.5, BLACK)
    call_hangup_ripple = mix(call_hangup_bg, BLACK, 0.15)
    group_members_bg = mix(call_bg_opaque, WHITE, 0.08)
    group_members_bg_over = mix(call_bg_opaque, WHITE, 0.14)
    group_members_bg_ripple = mix(call_bg_opaque, WHITE, 0.22)
    on_call_accent = ensure_contrast_all(
        accent,
        [call_bg_opaque, group_members_bg, group_members_bg_over],
        4.5,
        WHITE,
    )
    call_bar_bg = accent_soft
    call_bar_bg_muted = mix(muted, bg, 0.45)

    # Icons and file thumbnails built from the avatar palette.
    settings_icon_bg = [
        ensure_contrast(color, WHITE, 4.5, BLACK) for color in AVATAR_PALETTE
    ]
    settings_icon_fg = WHITE
    settings_icon_archive = ensure_contrast(muted, WHITE, 4.5, BLACK)
    file_palette = [
        ensure_contrast(AVATAR_PALETTE[index], surface, 4.5, text)
        for index in (4, 2, 0, 3)
    ]
    file_variant_dark = [
        ensure_contrast(mix(base, text, 0.12), surface, 4.5, text) for base in file_palette
    ]
    file_variant_over = [
        ensure_contrast(mix(base, text, 0.08), surface, 4.5, text) for base in file_palette
    ]
    file_variant_selected = [
        ensure_contrast(mix(base, text, 0.18), surface, 4.5, text) for base in file_palette
    ]

    # Call/file circles keep surface-ink readable by moving toward text.
    file_in_bg = accent
    file_in_bg_over = ensure_contrast(mix(accent, text, 0.12), surface, 4.5, text)
    file_in_bg_selected = ensure_contrast(mix(accent, text, 0.20), surface, 4.5, text)
    file_out_bg = accent_ink
    file_out_bg_over = ensure_contrast(
        mix(accent_ink, bubble_out, 0.12), bubble_out, 4.5, text
    )
    file_out_bg_selected = ensure_contrast(
        mix(accent_ink, msg_out_bg_selected, 0.18), msg_out_bg_selected, 4.5, text
    )
    file_in_icon = surface
    file_in_icon_selected = accent_soft
    # Icon color sits on file circle backgrounds; keep a readable ink while
    # preserving the upstream role (incoming uses message bg, outgoing bubble).
    file_in_icon_safe = ensure_contrast(file_in_icon, file_in_bg, 4.5, text)
    file_in_icon_selected_safe = ensure_contrast(
        file_in_icon_selected, file_in_bg_selected, 4.5, text
    )
    # The outgoing icon is the outgoing bubble colour; use the circle colour
    # to carry contrast (adjusting only if a future token change needs it).
    file_out_icon_safe = bubble_out
    if contrast(bubble_out, file_out_bg) < 4.5:
        file_out_bg = ensure_contrast(file_out_bg, bubble_out, 4.5, text)
    if contrast(bubble_out, file_out_bg_over) < 4.5:
        file_out_bg_over = ensure_contrast(file_out_bg_over, bubble_out, 4.5, text)
    if contrast(msg_out_bg_selected, file_out_bg_selected) < 4.5:
        file_out_bg_selected = ensure_contrast(
            file_out_bg_selected, msg_out_bg_selected, 4.5, text
        )

    avatar_bg2 = [mix(color, BLACK, 0.18) for color in AVATAR_PALETTE]
    userpic_fg = WHITE if min(contrast(WHITE, c) for c in AVATAR_PALETTE) >= min(
        contrast(BLACK, c) for c in AVATAR_PALETTE
    ) else BLACK
    peer_backgrounds = [
        msg_in_bg,
        msg_out_bg,
        msg_in_bg_selected,
        msg_out_bg_selected,
    ]
    peer_names = [
        ensure_contrast_all(color, peer_backgrounds, 4.5, text)
        for color in AVATAR_PALETTE
    ]

    out: dict[str, str] = {}

    def put(key: str, value: str) -> None:
        if key in out:
            raise RuntimeError(f"duplicate palette assignment: {key}")
        out[key] = normalize(value)

    # basic / window
    put("windowBg", bg)
    put("windowFg", text)
    put("windowBgOver", hover)
    put("windowBgRipple", ripple)
    put("windowFgOver", text)
    put("windowSubTextFg", muted)
    put("windowSubTextFgOver", muted_over)
    put("windowBoldFg", text)
    put("windowBoldFgOver", text)
    put("windowBgActive", accent)
    put("windowFgActive", on_accent)
    put("windowActiveTextFg", accent_ink)
    put("windowShadowFg", shadow)
    put("windowShadowFgFallback", surface2)
    put("shadowFg", shadow)
    put("slideFadeOutBg", alpha(BLACK, 0x5a if dark else 0x3c))
    put("slideFadeOutShadowFg", shadow)
    put("imageBg", BLACK)
    put("imageBgTransparent", WHITE)

    # buttons
    put("activeButtonBg", accent)
    put("activeButtonBgOver", outlined_hover)
    put("activeButtonBgRipple", outlined_ripple)
    put("activeButtonFg", on_accent)
    put("activeButtonFgOver", on_accent)
    put("activeButtonSecondaryFg", on_accent)
    put("activeButtonSecondaryFgOver", on_accent)
    put("activeLineFg", accent)
    put("activeLineFgError", danger)
    put("lightButtonBg", surface)
    put("lightButtonBgOver", light_button_hover)
    put("lightButtonBgRipple", ripple)
    put("lightButtonFg", accent_ink)
    put("lightButtonFgOver", accent_ink)
    put("attentionButtonFg", danger)
    put("attentionButtonFgOver", danger)
    put("attentionButtonBgOver", attention_bg_over)
    put("attentionButtonBgRipple", attention_bg_ripple)

    # menus
    put("menuBg", surface)
    put("menuBgOver", hover)
    put("menuBgRipple", ripple)
    put("menuIconFg", muted)
    put("menuIconFgOver", text)
    put("menuSubmenuArrowFg", muted)
    put("menuFgDisabled", disabled)
    put("menuSeparatorFg", line)
    put("scrollBarBg", scroll_fg)
    put("scrollBarBgOver", scroll_fg_over)
    put("scrollBg", scroll_bg)
    put("scrollBgOver", scroll_bg_over)
    put("smallCloseIconFg", muted)
    put("smallCloseIconFgOver", text)
    put("radialFg", on_accent)
    put("radialBg", alpha(BLACK, 0x56))
    put("placeholderFg", muted)
    put("placeholderFgActive", muted_over)
    put("inputBorderFg", line)
    put("filterInputBorderFg", accent)
    put("filterInputActiveBg", surface)
    put("filterInputInactiveBg", surface2)
    put("checkboxFg", muted)

    # bot keyboard
    put("botKbBg", surface2)
    put("botKbDownBg", line)
    put("botKbColor", text)
    put("botKbPrimaryBg", alpha(accent, 0xcc))
    put("botKbDangerBg", alpha(danger, 0xcc))
    put("botKbSuccessBg", alpha(ok_ink, 0xcc))
    put("botKbInlinePrimaryBg", alpha(accent, 0xb3))
    put("botKbInlineDangerBg", alpha(danger, 0xb3))
    put("botKbInlineSuccessBg", alpha(ok_ink, 0xb3))
    put("sliderBgInactive", line)
    put("sliderBgActive", accent)
    put("tooltipBg", surface2)
    put("tooltipFg", text)
    put("tooltipBorderFg", line)

    # custom title bar
    put("titleShadow", alpha(BLACK, 0x0f))
    put("titleBg", bg)
    put("titleBgActive", bg)
    put("titleButtonBg", bg)
    put("titleButtonFg", muted)
    put("titleButtonBgOver", surface2)
    put("titleButtonFgOver", text)
    put("titleButtonBgActive", bg)
    put("titleButtonFgActive", muted)
    put("titleButtonBgActiveOver", surface2)
    put("titleButtonFgActiveOver", text)
    put("titleButtonCloseBg", bg)
    put("titleButtonCloseFg", muted)
    put("titleButtonCloseBgOver", danger)
    put("titleButtonCloseFgOver", best_on(danger))
    put("titleButtonCloseBgActive", bg)
    put("titleButtonCloseFgActive", muted)
    put("titleButtonCloseBgActiveOver", danger)
    put("titleButtonCloseFgActiveOver", best_on(danger))
    put("titleFg", muted)
    put("titleFgActive", text)

    # tray
    put("trayCounterBg", danger)
    put("trayCounterBgMute", muted)
    put("trayCounterFg", on_accent)
    put("trayCounterBgMacInvert", surface)
    put("trayCounterFgMacInvert", text)

    # layers / boxes
    put("layerBg", alpha(BLACK, 0x7f))
    put("cancelIconFg", muted)
    put("cancelIconFgOver", text)
    put("boxBg", surface)
    put("boxTextFg", text)
    put("boxTextFgGood", ok_ink)
    put("secretChatFg", ok_ink)
    put("boxTextFgError", ensure_contrast(danger, surface, 4.5, text))
    put("boxTitleFg", text)
    put("boxSearchBg", surface2)
    put("boxTitleAdditionalFg", muted)
    put("boxTitleCloseFg", muted)
    put("boxTitleCloseFgOver", text)
    put("boxDividerBg", line)
    put("boxDividerFg", line)
    put("paymentsTipActive", ok_ink)
    put("membersAboutLimitFg", muted)
    put("contactsBg", surface)
    put("contactsBgOver", hover)
    put("contactsNameFg", text)
    put("contactsStatusFg", muted)
    put("contactsStatusFgOver", muted_over)
    put("contactsStatusFgOnline", accent_ink)
    put("photoCropFadeBg", alpha(BLACK, 0x7f))
    put("photoCropPointFg", alpha(WHITE, 0x7f))
    put("callArrowFg", ensure_contrast(ok_ink, msg_in_bg, 4.5, text))
    put("callArrowMissedFg", ensure_contrast(danger, msg_in_bg, 4.5, text))

    # intro
    put("introBg", bg)
    put("introTitleFg", text)
    put("introDescriptionFg", muted)
    put("introCoverTopBg", accent)
    put("introCoverBottomBg", mix(accent, accent_soft, 0.55))
    put("introCoverIconsFg", mix(accent, on_accent, 0.55))
    put("introCoverPlaneTrace", alpha(mix(accent, on_accent, 0.55), 0x69))
    put("introCoverPlaneInner", mix(accent_soft, surface, 0.4))
    put("introCoverPlaneOuter", mix(accent_ink, accent, 0.4))
    put("introCoverPlaneTop", surface)

    # dialogs
    put("dialogsMenuIconFg", muted)
    put("dialogsMenuIconFgOver", text)
    put("dialogsBg", surface)
    put("dialogsNameFg", dialog_text)
    put("dialogsChatIconFg", dialog_text)
    put("dialogsDateFg", dialog_sub)
    put("dialogsTextFg", dialog_sub)
    put("dialogsTextFgService", dialog_service)
    put("dialogsDraftFg", dialog_draft)
    put("dialogsVerifiedIconBg", accent)
    put("dialogsVerifiedIconFg", on_accent)
    put("dialogsSendingIconFg", muted)
    put("dialogsSentIconFg", accent)
    put("dialogsUnreadBg", accent)
    put("dialogsUnreadBgMuted", muted)
    put("dialogsUnreadFg", on_accent)
    put("dialogsArchiveFg", text)
    put("dialogsOnlineBadgeFg", accent_ink)
    put("dialogsScamFg", ensure_contrast(danger, surface, 4.5, text))

    put("dialogsBgOver", surface2)
    put("dialogsNameFgOver", dialog_text)
    put("dialogsChatIconFgOver", dialog_text)
    put("dialogsDateFgOver", dialog_sub)
    put("dialogsTextFgOver", dialog_sub)
    put("dialogsTextFgServiceOver", dialog_service)
    put("dialogsDraftFgOver", dialog_draft)
    put("dialogsVerifiedIconBgOver", accent)
    put("dialogsVerifiedIconFgOver", on_accent)
    put("dialogsSendingIconFgOver", muted)
    put("dialogsSentIconFgOver", accent)
    put("dialogsUnreadBgOver", accent)
    put("dialogsUnreadBgMutedOver", muted)
    put("dialogsUnreadFgOver", on_accent)
    put("dialogsArchiveFgOver", text)
    put("dialogsScamFgOver", ensure_contrast(danger, surface2, 4.5, text))

    put("dialogsBgActive", accent_soft)
    put("dialogsNameFgActive", text)
    put("dialogsChatIconFgActive", text)
    put("dialogsDateFgActive", muted)
    put("dialogsTextFgActive", text)
    put("dialogsTextFgServiceActive", accent_ink)
    put("dialogsDraftFgActive", dialog_draft_selected)
    put("dialogsVerifiedIconBgActive", accent)
    put("dialogsVerifiedIconFgActive", on_accent)
    put("dialogsSendingIconFgActive", muted)
    put("dialogsSentIconFgActive", accent)
    put("dialogsUnreadBgActive", accent)
    put("dialogsUnreadBgMutedActive", muted)
    put("dialogsUnreadFgActive", on_accent)
    put("dialogsOnlineBadgeFgActive", accent_ink)
    put("dialogsScamFgActive", dialog_draft_selected)
    put("dialogsRippleBg", line)
    put("dialogsRippleBgActive", mix(accent, accent_soft, 0.35))

    # search / headers
    put("searchedBarBg", surface2)
    put("searchedBarFg", text)
    put("searchedTextMatchBg", warn)
    put("searchedTextMatchFg", ensure_contrast(warn_ink, warn, 4.5, text))
    put("searchedTextCurrentMatchBg", search_current_bg)
    put("searchedTextCurrentMatchFg", search_current_fg)
    put("topBarBg", bg)

    # emoji / stickers
    put("emojiPanBg", surface)
    put("emojiPanCategories", surface2)
    put("emojiPanHeaderFg", muted)
    put("emojiPanHeaderBg", alpha(surface, 0xf2))
    put("emojiIconFg", muted)
    put("emojiSubIconFgActive", text)
    put("stickerPanDeleteBg", danger)
    put("stickerPanDeleteFg", best_on(danger))
    put("stickerPreviewBg", alpha(surface, 0xb0))
    put("stickerPanPremium1", accent)
    put("stickerPanPremium2", accent_ink)

    # history text / links / media status
    put("historyTextInFg", bubble_text)
    put("historyTextInFgSelected", bubble_text)
    put("historyTextOutFg", bubble_text)
    put("historyTextOutFgSelected", bubble_text)
    put("historyLinkInFg", link_ink)
    put("historyLinkInFgSelected", link_ink)
    put("historyLinkOutFg", link_ink)
    put("historyLinkOutFgSelected", link_ink)
    put("historyFileNameInFg", text)
    put("historyFileNameInFgSelected", text)
    put("historyFileNameOutFg", text)
    put("historyFileNameOutFgSelected", text)
    put("historyOutIconFg", accent)
    put("historyOutIconFgSelected", accent)
    put("historyIconFgInverted", WHITE)
    put("historySendingOutIconFg", accent)
    put("historySendingInIconFg", muted)
    put("historySendingInvertedIconFg", alpha(WHITE, 0xc8))
    call_arrow = ensure_contrast(ok_ink, msg_in_bg, 4.5, text)
    call_arrow_selected = ensure_contrast(ok_ink, msg_in_bg_selected, 4.5, text)
    call_arrow_out = ensure_contrast(ok_ink, msg_out_bg, 4.5, text)
    call_arrow_out_selected = ensure_contrast(ok_ink, msg_out_bg_selected, 4.5, text)
    call_missed = ensure_contrast(danger, msg_in_bg, 4.5, text)
    call_missed_selected = ensure_contrast(danger, msg_in_bg_selected, 4.5, text)
    put("historyCallArrowInFg", call_arrow)
    put("historyCallArrowInFgSelected", call_arrow_selected)
    put("historyCallArrowMissedInFg", call_missed)
    put("historyCallArrowMissedInFgSelected", call_missed_selected)
    put("historyCallArrowOutFg", call_arrow_out)
    put("historyCallArrowOutFgSelected", call_arrow_out_selected)
    put("historyUnreadBarBg", surface)
    put("historyUnreadBarBorder", shadow)
    put("historyUnreadBarFg", accent_ink)
    put("historyForwardChooseBg", alpha(BLACK, 0x4c))
    put("historyForwardChooseFg", WHITE)

    # peers / avatars
    for index in range(8):
        n = index + 1
        put(f"historyPeer{n}NameFg", peer_names[index])
        put(f"historyPeer{n}NameFgSelected", peer_names[index])
        put(f"historyPeer{n}UserpicBg", AVATAR_PALETTE[index])
    put("historyPeerUserpicFg", userpic_fg)
    put("historyPeerSavedMessagesBg", AVATAR_PALETTE[3])
    put("historyPeerArchiveUserpicBg", ensure_contrast(muted, WHITE, 4.5, BLACK))
    for index in range(8):
        n = index + 1
        put(f"historyPeer{n}UserpicBg2", avatar_bg2[index])
    put("historyPeerSavedMessagesBg2", avatar_bg2[3])

    # settings icons: slots 1..6 use avatar colours 1..6, slot 8 uses 8.
    for slot in range(1, 7):
        put(f"settingsIconBg{slot}", settings_icon_bg[slot - 1])
    put("settingsIconBg8", settings_icon_bg[7])
    put("settingsIconBgArchive", settings_icon_archive)
    put("settingsIconFg", settings_icon_fg)

    # history scrollbars
    put("historyScrollBarBg", scroll_fg)
    put("historyScrollBarBgOver", scroll_fg_over)
    put("historyScrollBg", scroll_bg)
    put("historyScrollBgOver", scroll_bg_over)

    # message bubbles and statuses
    put("msgInBg", msg_in_bg)
    put("msgInBgSelected", msg_in_bg_selected)
    put("msgOutBg", msg_out_bg)
    put("msgOutBgSelected", msg_out_bg_selected)
    put("msgSelectOverlay", alpha(accent, 0x4c))
    put("msgStickerOverlay", alpha(accent, 0x7f))
    put("msgInServiceFg", service_ink)
    put("msgInServiceFgSelected", service_ink)
    put("msgOutServiceFg", service_ink)
    put("msgOutServiceFgSelected", service_ink)
    put("msgInShadow", alpha(BLACK, 0x1f))
    put("msgInShadowSelected", alpha(BLACK, 0x29))
    put("msgOutShadow", alpha(BLACK, 0x1a))
    put("msgOutShadowSelected", alpha(BLACK, 0x24))
    put("msgInDateFg", bubble_time)
    put("msgInDateFgSelected", bubble_time)
    put("msgOutDateFg", bubble_time)
    put("msgOutDateFgSelected", bubble_time)
    put("msgServiceFg", text)
    put("msgServiceBg", surface2)
    put("msgServiceBgSelected", accent_soft)
    put("msgInReplyBarColor", accent)
    put("msgInReplyBarSelColor", accent)
    put("msgOutReplyBarColor", accent)
    put("msgOutReplyBarSelColor", accent)
    put("msgImgReplyBarColor", accent)
    put("msgInMonoFg", accent_ink)
    put("msgOutMonoFg", accent_ink)
    put("msgInMonoFgSelected", accent_ink)
    put("msgOutMonoFgSelected", accent_ink)
    put("msgDateImgFg", WHITE)
    put("msgDateImgBg", alpha(BLACK, 0x54))
    put("msgDateImgBgOver", alpha(BLACK, 0x74))
    put("msgDateImgBgSelected", alpha(BLACK, 0x94))
    put("msgFileThumbLinkInFg", accent_ink)
    put("msgFileThumbLinkInFgSelected", accent_ink)
    put("msgFileThumbLinkOutFg", accent_ink)
    put("msgFileThumbLinkOutFgSelected", accent_ink)
    put("msgFileInBg", file_in_bg)
    put("msgFileInBgOver", file_in_bg_over)
    put("msgFileInBgSelected", file_in_bg_selected)
    put("msgFileOutBg", file_out_bg)
    put("msgFileOutBgSelected", file_out_bg_selected)
    for slot in range(4):
        n = slot + 1
        put(f"msgFile{n}Bg", file_palette[slot])
        put(f"msgFile{n}BgDark", file_variant_dark[slot])
        put(f"msgFile{n}BgOver", file_variant_over[slot])
        put(f"msgFile{n}BgSelected", file_variant_selected[slot])
    put("historyFileInIconFg", file_in_icon_safe)
    put("historyFileInIconFgSelected", file_in_icon_selected_safe)
    put("historyFileInRadialFg", file_in_icon_safe)
    put("historyFileInRadialFgSelected", file_in_icon_selected_safe)
    put("historyFileOutIconFg", bubble_out)
    put("historyFileOutIconFgSelected", msg_out_bg_selected)
    put("historyFileOutRadialFg", bubble_out)
    put("historyFileOutRadialFgSelected", msg_out_bg_selected)
    put("historyFileThumbIconFg", surface)
    put("historyFileThumbIconFgSelected", surface)
    put("historyFileThumbRadialFg", surface)
    put("historyFileThumbRadialFgSelected", surface)
    put("historyVideoMessageProgressFg", surface)

    waveform_in_inactive = mix(muted, msg_in_bg, 0.55)
    waveform_in_inactive_sel = mix(muted, msg_in_bg_selected, 0.55)
    waveform_out_inactive = mix(muted, msg_out_bg, 0.55)
    waveform_out_inactive_sel = mix(muted, msg_out_bg_selected, 0.55)
    put("msgWaveformInActive", accent)
    put("msgWaveformInActiveSelected", accent)
    put("msgWaveformInInactive", waveform_in_inactive)
    put("msgWaveformInInactiveSelected", waveform_in_inactive_sel)
    put("msgWaveformOutActive", accent)
    put("msgWaveformOutActiveSelected", accent)
    put("msgWaveformOutInactive", waveform_out_inactive)
    put("msgWaveformOutInactiveSelected", waveform_out_inactive_sel)
    put("msgBotKbOverBgAdd", alpha(WHITE, 0x20))
    put("msgBotKbIconFg", text)
    put("msgBotKbRippleBg", alpha(BLACK, 0x20))
    put("mediaInFg", bubble_time)
    put("mediaInFgSelected", bubble_time)
    put("mediaOutFg", bubble_time)
    put("mediaOutFgSelected", bubble_time)
    put("youtubePlayIconBg", alpha(danger, 0xc8))
    put("youtubePlayIconFg", WHITE)
    put("videoPlayIconBg", alpha(BLACK, 0x7f))
    put("videoPlayIconFg", WHITE)
    put("toastBg", toast_bg)
    put("toastFg", toast_fg)

    # scroll-to-bottom / composer
    put("historyToDownBg", surface)
    put("historyToDownBgOver", surface2)
    put("historyToDownBgRipple", ripple)
    put("historyToDownFg", muted)
    put("historyToDownFgOver", text)
    put("historyToDownShadow", alpha(BLACK, 0x40))
    put("historyComposeAreaBg", bg)
    put("historyComposeAreaFg", text)
    put("historyComposeAreaFgService", muted)
    put("historyComposeIconFg", muted)
    put("historyComposeIconFgOver", text)
    put("historySendIconFg", accent)
    put("historySendIconFgOver", outlined_hover)
    put("historyPinnedBg", bg)
    put("historyReplyBg", bg)
    put("historyReplyIconFg", accent)
    put("historyReplyCancelFg", muted)
    put("historyReplyCancelFgOver", text)
    put("historyComposeButtonBg", bg)
    put("historyComposeButtonBgOver", surface2)
    put("historyComposeButtonBgRipple", ripple)
    put("mapPointDrop", danger)
    put("mapPointDot", WHITE)

    # overview
    put("overviewCheckBg", alpha(BLACK, 0x40))
    put("overviewCheckBgActive", accent)
    put("overviewCheckBorder", surface)
    put("overviewCheckFgActive", on_accent)
    put("overviewPhotoSelectOverlay", alpha(accent, 0x33))

    # profile / settings
    put("profileStatusFgOver", muted)
    put("profileVerifiedCheckBg", accent)
    put("profileVerifiedCheckFg", on_accent)
    put("profileAdminStartFg", accent)
    put("notificationsBoxMonitorFg", text)
    put("notificationsBoxScreenBg", accent_soft)
    put("notificationSampleUserpicFg", accent)
    put("notificationSampleCloseFg", muted)
    put("notificationSampleTextFg", muted)
    put("notificationSampleNameFg", text)
    put("mainMenuBg", surface)
    put("mainMenuCoverBg", accent_soft)
    put("mainMenuCloudFg", on_accent)
    put("mainMenuCloudBg", accent)
    put("mediaPlayerBg", surface)
    put("mediaPlayerActiveFg", accent)
    put("mediaPlayerInactiveFg", muted)
    put("mediaPlayerDisabledFg", mix(accent, surface, 0.55))

    # media viewer
    put("mediaviewFileBg", surface)
    put("mediaviewFileNameFg", text)
    put("mediaviewFileSizeFg", muted)
    put("mediaviewFileRedCornerFg", danger)
    put("mediaviewFileYellowCornerFg", AVATAR_PALETTE[3])
    put("mediaviewFileGreenCornerFg", ok_ink)
    put("mediaviewFileBlueCornerFg", AVATAR_PALETTE[4])
    put("mediaviewFileExtFg", accent_ink)
    put("mediaviewMenuBg", surface)
    put("mediaviewMenuBgOver", surface2)
    put("mediaviewMenuBgRipple", line)
    put("mediaviewMenuFg", text)
    put("mediaviewBg", alpha(BLACK, 0xeb))
    put("mediaviewVideoBg", BLACK)
    put("mediaviewControlBg", alpha(BLACK, 0x3c))
    put("mediaviewControlFg", WHITE)
    put("mediaviewCaptionBg", alpha(BLACK, 0x80))
    put("mediaviewCaptionFg", WHITE)
    put("mediaviewTextLinkFg", media_link)
    put("mediaviewSaveMsgBg", toast_bg)
    put("mediaviewSaveMsgFg", toast_fg)
    playback_active = mix(WHITE, accent, 0.18)
    playback_inactive = mix(BLACK, accent, 0.18)
    playback_active_over = WHITE
    playback_inactive_over = mix(BLACK, accent, 0.30)
    put("mediaviewPlaybackActive", playback_active)
    put("mediaviewPlaybackInactive", playback_inactive)
    put("mediaviewPlaybackActiveOver", playback_active_over)
    put("mediaviewPlaybackInactiveOver", playback_inactive_over)
    put("mediaviewPlaybackProgressFg", alpha(WHITE, 0xc7))
    put("mediaviewPlaybackIconFg", playback_active)
    put("mediaviewPlaybackIconFgOver", playback_active_over)
    put("mediaviewPlaybackIconRipple", alpha(WHITE, 0x14))
    put("mediaviewPipControlsFg", alpha(WHITE, 0xd9))
    put("mediaviewPipControlsFgOver", WHITE)
    put("mediaviewPipPlaybackActive", alpha(WHITE, 0xda))
    put("mediaviewPipPlaybackInactive", alpha(WHITE, 0x26))
    put("mediaviewTransparentBg", WHITE)
    put("mediaviewTransparentFg", mix(WHITE, line, 0.25))
    put("notificationBg", surface)

    # calls
    put("callBg", call_bg)
    put("callBgOpaque", call_bg_opaque)
    put("callBgButton", call_bg_button)
    put("callNameFg", WHITE)
    put("callStatusFg", call_status)
    put("callIconBg", call_icon_bg)
    put("callIconFg", WHITE)
    put("callIconBgActive", call_icon_bg_active)
    put("callIconFgActive", call_icon_fg_active)
    put("callIconActiveRipple", call_icon_active_ripple)
    put("callAnswerBg", call_answer_bg)
    put("callAnswerRipple", call_answer_ripple)
    put("callAnswerBgOuter", alpha(ok_ink, 0x26))
    put("callHangupBg", call_hangup_bg)
    put("callHangupRipple", call_hangup_ripple)
    put("callMuteRipple", alpha(WHITE, 0x12))

    put("groupCallBg", call_bg_opaque)
    put("groupCallActiveFg", on_call_accent)
    put("groupCallMembersBg", group_members_bg)
    put("groupCallMembersBgOver", group_members_bg_over)
    put("groupCallMembersBgRipple", group_members_bg_ripple)
    put("groupCallMembersFg", WHITE)
    group_bgs = [group_members_bg, group_members_bg_over]
    group_active = ensure_contrast_all(ok_ink, group_bgs, 4.5, WHITE)
    group_inactive = ensure_contrast_all(muted, group_bgs, 4.5, WHITE)
    group_muted = ensure_contrast_all(danger, group_bgs, 4.5, WHITE)
    group_not_joined = ensure_contrast_all(
        mix(muted, call_bg_opaque, 0.25), group_bgs, 4.5, WHITE
    )
    put("groupCallMemberActiveIcon", group_active)
    put("groupCallMemberActiveStatus", group_active)
    put("groupCallMemberInactiveIcon", group_inactive)
    put("groupCallMemberInactiveStatus", on_call_accent)
    put("groupCallMemberMutedIcon", group_muted)
    put("groupCallMemberNotJoinedStatus", group_not_joined)
    put("groupCallIconFg", WHITE)
    put("groupCallLive1", call_answer_bg)
    put("groupCallLive2", mix(call_answer_bg, WHITE, 0.16))
    put("groupCallMuted1", on_call_accent)
    put("groupCallMuted2", mix(on_call_accent, WHITE, 0.22))
    put(
        "groupCallForceMutedBar1",
        danger,
    )
    put(
        "groupCallForceMutedBar2",
        ensure_contrast(warn_ink, group_members_bg, 3.0, WHITE),
    )
    put("groupCallForceMutedBar3", on_call_accent)
    put("groupCallForceMuted1", call_hangup_bg)
    put(
        "groupCallForceMuted2",
        ensure_contrast(AVATAR_PALETTE[1], group_members_bg, 3.0, WHITE),
    )
    put("groupCallForceMuted3", on_call_accent)
    put("groupCallMenuBg", group_members_bg)
    put("groupCallMenuBgOver", group_members_bg_over)
    put("groupCallMenuBgRipple", group_members_bg_ripple)
    put("groupCallLeaveBg", alpha(call_hangup_bg, 0x7f))
    put("groupCallLeaveBgRipple", alpha(call_hangup_ripple, 0x9e))
    put("groupCallVideoTextFg", alpha(WHITE, 0xe0))
    put("groupCallVideoSubTextFg", alpha(WHITE, 0xc0))
    put("callBarBg", call_bar_bg)
    put("callBarMuteRipple", mix(accent, accent_soft, 0.35))
    put("callBarBgMuted", call_bar_bg_muted)
    put("callBarFg", text)
    put("importantTooltipBg", toast_bg)
    put("importantTooltipFg", toast_fg)
    put("importantTooltipFgLink", media_link)
    put("outdatedFg", WHITE)
    put("outdateSoonBg", ensure_contrast(warn_ink, WHITE, 4.5, BLACK))
    put("outdatedBg", ensure_contrast(danger, WHITE, 4.5, BLACK))
    put("spellUnderline", alpha(danger, 0x88))

    # wallet
    put("walletTitleBg", bg)
    put("walletTitleBgActive", bg)
    put("walletTitleButtonBg", bg)
    put("walletTitleButtonFg", muted)
    put("walletTitleButtonBgOver", surface2)
    put("walletTitleButtonFgOver", text)
    put("walletTitleButtonBgActive", bg)
    put("walletTitleButtonFgActive", muted)
    put("walletTitleButtonBgActiveOver", surface2)
    put("walletTitleButtonFgActiveOver", text)
    put("walletTitleButtonCloseBg", bg)
    put("walletTitleButtonCloseFg", muted)
    put("walletTitleButtonCloseBgOver", danger)
    put("walletTitleButtonCloseFgOver", best_on(danger))
    put("walletTitleButtonCloseBgActive", bg)
    put("walletTitleButtonCloseFgActive", muted)
    put("walletTitleButtonCloseBgActiveOver", danger)
    put("walletTitleButtonCloseFgActiveOver", best_on(danger))
    put("walletTopBg", accent_soft)
    put("walletBalanceFg", text)
    put("walletSubBalanceFg", accent_ink)
    put("walletTopLabelFg", muted)
    put("walletTopIconFg", muted)
    put("walletTopIconRipple", alpha(accent, 0x1f))

    # folder sidebar
    put("sideBarBg", surface)
    put("sideBarBgActive", accent_soft)
    put("sideBarBgRipple", line)
    put("sideBarTextFg", muted)
    put("sideBarTextFgActive", accent_ink)
    put("sideBarIconFg", muted)
    put("sideBarIconFgActive", accent_ink)
    put("sideBarBadgeBg", accent)
    put("sideBarBadgeBgActive", accent)
    put("sideBarBadgeBgMuted", muted)
    put("sideBarBadgeBgMutedActive", accent)
    put("sideBarBadgeFg", on_accent)

    put("songCoverOverlayFg", alpha(BLACK, 0x66))
    put("photoEditorItemBaseHandleFg", accent)
    put("premiumButtonBg1", accent)
    put("premiumButtonBg2", mix(accent, accent_ink, 0.5))
    put("premiumButtonBg3", accent_ink)
    put("premiumButtonFg", on_accent)
    put("premiumIconBg1", AVATAR_PALETTE[3])
    put("premiumIconBg2", AVATAR_PALETTE[0])
    put("premiumIconBg3", AVATAR_PALETTE[2])
    put("statisticsChartInactive", alpha(muted, 0x99))
    put("statisticsChartActive", alpha(accent, 0xd8))
    put("statisticsChartLineBlue", AVATAR_PALETTE[4])
    put("statisticsChartLineGreen", ok_ink)
    put("statisticsChartLineRed", danger)
    put("statisticsChartLineGolden", AVATAR_PALETTE[3])
    put("statisticsChartLineLightblue", mix(AVATAR_PALETTE[4], WHITE, 0.35))
    put("statisticsChartLineLightgreen", mix(ok_ink, WHITE, 0.30))
    put("statisticsChartLineOrange", AVATAR_PALETTE[0])
    put("statisticsChartLineIndigo", AVATAR_PALETTE[1])
    put("statisticsChartLinePurple", mix(accent, AVATAR_PALETTE[1], 0.4))
    put("statisticsChartLineCyan", mix(AVATAR_PALETTE[4], AVATAR_PALETTE[2], 0.5))
    put("creditsBg1", warn)
    put("creditsBg2", mix(warn, surface, 0.35))
    put("creditsBg3", mix(warn, accent_soft, 0.5))
    put("creditsFg", warn_ink)
    put("creditsStroke", mix(warn_ink, accent, 0.4))
    put("currencyFg", accent_ink)
    put("rankAdminFg", ok_ink)
    put("rankOwnerFg", accent_ink)
    put("rankUserFg", muted)
    put("dialogsMentionIconFg", accent_ink)
    put("dialogsReactionIconFg", ensure_contrast(danger, surface, 4.5, text))
    put("dialogsPollIconFg", accent_ink)

    return out


def render_theme(theme_id: str, keys: list[str]) -> str:
    colors = build_colors(theme_id)
    missing = [key for key in keys if key not in colors]
    extra = sorted(set(colors) - set(keys))
    if missing:
        raise RuntimeError(f"{theme_id}: missing palette keys: {missing[:10]}")
    if extra:
        raise RuntimeError(f"{theme_id}: unknown palette keys: {extra[:10]}")
    if len(colors) != len(keys):
        raise RuntimeError(f"{theme_id}: key count {len(colors)} != {len(keys)}")
    title = THEME_TITLES[theme_id]
    lines = [
        f"// {title} - generated by beygram/theme/generate_theme.py; do not edit.",
        f"// Source of palette keys: telegram lib_ui ui/colors.palette @ 947266b0ffbc8624c20eac787cf7095fe4927530",
    ]
    for key in keys:
        lines.append(f"{key}: {colors[key]};")
    return "\n".join(lines) + "\n"


def generated_files() -> dict[Path, str]:
    keys = _load_keys()
    result: dict[Path, str] = {}
    for filename, theme_id in THEME_FILES.items():
        result[RESOURCES_DIR / filename] = render_theme(theme_id, keys)
    return result


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--check",
        action="store_true",
        help="verify committed theme files are up to date without writing",
    )
    args = parser.parse_args(argv)
    files = generated_files()
    if args.check:
        stale = []
        for path, expected in files.items():
            if not path.exists():
                stale.append(f"{path}: missing")
                continue
            actual = path.read_bytes()
            if actual != expected.encode("utf-8"):
                stale.append(f"{path}: differs from generated output")
        if stale:
            for line in stale:
                print(line, file=sys.stderr)
            return 1
        print(f"OK: {len(files)} generated theme files are up to date")
        return 0
    for path, content in files.items():
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("w", encoding="utf-8", newline="\n") as handle:
            handle.write(content)
        print(f"wrote {path.relative_to(REPO_ROOT)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
