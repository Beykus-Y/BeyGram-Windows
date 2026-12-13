#!/usr/bin/env python3
"""Check the BeyGram chat chrome tokens, contrast and size math."""

from pathlib import Path
import re
import sys

ROOT = Path(__file__).resolve().parents[2]
STYLE = ROOT / "Telegram/SourceFiles/ui/chat/chat.style"
CODE = ROOT / "Telegram/SourceFiles/ui/chat/beygram_chat_chrome.cpp"


def fail(message):
    print(f"FAIL: {message}")
    raise SystemExit(1)


def style_value(name):
    text = STYLE.read_text(encoding="utf-8")
    match = re.search(rf"^{re.escape(name)}:\s*([0-9.]+)(px)?;", text, re.M)
    if not match:
        fail(f"missing style token {name}")
    return float(match.group(1)), bool(match.group(2))


def code_value(pattern, label):
    text = CODE.read_text(encoding="utf-8")
    match = re.search(pattern, text, re.M)
    if not match:
        fail(f"missing {label} in {CODE.relative_to(ROOT)}")
    return match.group(1)


def code_block(name):
    text = CODE.read_text(encoding="utf-8")
    match = re.search(rf"^void {name}\(.*?^}}\n", text, re.M | re.S)
    if not match:
        fail(f"missing {name} in {CODE.relative_to(ROOT)}")
    return match.group(0)


def rgb(value):
    return tuple(int(value[index:index + 2], 16) for index in (0, 2, 4))


def blend(base, accent, amount):
    return tuple(int(round(a + (b - a) * amount)) for a, b in zip(base, accent))


def luminance(color):
    def channel(value):
        value = value / 255.0
        return value / 12.92 if value <= 0.04045 else ((value + 0.055) / 1.055) ** 2.4
    red, green, blue = (channel(value) for value in color)
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def contrast(first, second):
    high, low = sorted((luminance(first), luminance(second)), reverse=True)
    return (high + 0.05) / (low + 0.05)


def scaled(value, scale):
    return int(value * scale + 0.5)


def geometry(area_width, area_height, at_bottom, accent_width, accent_height, inset):
    available_width = max(area_width - 2 * inset, 0)
    available_height = max(area_height - 2 * inset, 0)
    width = min(accent_width, available_width)
    height = min(accent_height, available_height)
    x = (area_width - width) // 2
    y = (area_height - inset - height) if at_bottom else inset
    return x, y, width, height


def check_paint_integration():
    view = ROOT / "Telegram/SourceFiles/history/view"
    descriptor = (view / "controls/history_view_compose_controls.h").read_text(encoding="utf-8")
    top_bar = (view / "history_view_top_bar_widget.cpp").read_text(encoding="utf-8")
    code = (view / "controls/history_view_compose_controls.cpp").read_text(encoding="utf-8")
    if "bool brandChrome = false;" not in descriptor:
        fail("composers that don't opt in must retain the original style")
    for filename in ("history_view_chat_section.cpp", "history_view_scheduled_section.cpp"):
        source = (view / filename).read_text(encoding="utf-8")
        if source.count(".brandChrome = true,") != 1:
            fail(f"exactly one chat composer opt-in expected in {filename}")
    for filename in (
        "Telegram/SourceFiles/history/view/history_view_welcome_messages_section.cpp",
        "Telegram/SourceFiles/media/stories/media_stories_reply.cpp",
        "Telegram/SourceFiles/settings/business/settings_shortcut_messages.cpp",
    ):
        if ".brandChrome" in (ROOT / filename).read_text(encoding="utf-8"):
            fail(f"auxiliary composer was accidentally opted in: {filename}")
    paint = top_bar.split("void TopBarWidget::paintEvent", 1)[1].split(
        "void TopBarWidget::paintTopBar", 1
    )[0]
    sections = re.findall(r"section == Section::(\w+)", paint)
    if sections != ["History", "Replies", "SavedSublist", "Scheduled"]:
        fail(f"unexpected branded top bar sections: {sections}")
    if "p.fillRect(area, st::topBarBg);" not in paint:
        fail("non-chat header must retain its original background")
    if not re.search(
        r"if \(brandChrome && slidingTop == -st::topBarHeight\) \{\s*"
        r"Ui::BeyGram::PaintChatHeaderChrome\(\s*p,\s*area,\s*st::topBarBg->c,\s*"
        r"st::topBarArrowPadding.bottom\(\)\);",
        paint,
    ) or "- st::topBarArrowPadding.bottom() - st::dialogsTextFont->height;" not in top_bar:
        fail("header chrome must protect the live status row and stay off during sliding")
    if "_backgroundRect ? _st.radius : 0" not in code:
        fail("composer accent must respect the actual rounded/flat surface")


def main():
    accent_width, accent_width_px = style_value("beygramChromeAccentWidth")
    accent_height, accent_height_px = style_value("beygramChromeAccentHeight")
    inset, inset_px = style_value("beygramChromeAccentInset")
    layers, _ = style_value("beygramChromeAccentAuraLayers")
    step, step_px = style_value("beygramChromeAccentAuraStep")
    light_opacity, _ = style_value("beygramChromeAccentAuraOpacityLight")
    dark_opacity, _ = style_value("beygramChromeAccentAuraOpacityDark")

    for name, value in (
        ("accentWidth", accent_width_px),
        ("accentHeight", accent_height_px),
        ("accentInset", inset_px),
        ("auraStep", step_px),
    ):
        if not value:
            fail(f"{name} must be a pixel token")
    if layers != int(layers) or layers < 1:
        fail("aura layer count must be a positive integer")
    if step <= 0 or accent_width <= 0 or accent_height <= 0 or inset <= 0:
        fail("accent tokens must be positive")
    if (accent_width, accent_height, inset) != (96, 2, 4):
        fail("accent line must stay 96 x 2 dp with a 4 dp inset")
    if layers != 3 or step != 3:
        fail("aura must stay 3 layers with a 3 dp step")
    if (light_opacity, dark_opacity) != (0.09, 0.14):
        fail("aura opacity drifted from the 9% / 14% tokens")

    aura_reach = layers * step
    if aura_reach <= inset:
        fail("aura no longer extends past the inset; review the surface clip")
    paint = code_block("PaintChromeAccent")
    for pattern, label in (
        (r"p\.save\(\);", "painter save"),
        (r"surface\.addRoundedRect\(QRectF\(area\), radius, radius\);", "rounded surface path"),
        (r"p\.setClipPath\(surface, Qt::IntersectClip\);", "surface clip"),
        (r"p\.restore\(\);", "painter restore"),
    ):
        if not re.search(pattern, paint):
            fail(f"missing {label} in PaintChromeAccent")
    save_at = paint.find("p.save();")
    clip_at = paint.find("p.setClipPath(surface, Qt::IntersectClip);")
    restore_at = paint.find("p.restore();")
    if not (0 <= save_at < clip_at < restore_at):
        fail("paint state must be saved before the clip and restored afterwards")

    light = rgb(code_value(r"constexpr auto kLightAccent = QRgb\(0x([0-9A-Fa-f]{6})\);", "light accent"))
    dark = rgb(code_value(r"constexpr auto kDarkAccent = QRgb\(0x([0-9A-Fa-f]{6})\);", "dark accent"))
    light_tint = float(code_value(r"constexpr auto kLightTint = ([0-9.]+);", "light tint"))
    dark_tint = float(code_value(r"constexpr auto kDarkTint = ([0-9.]+);", "dark tint"))
    if light != (0x2A, 0x7F, 0x76) or dark != (0x56, 0xC0, 0xB5):
        fail("accent colours drifted from the BeyGram jade tokens")
    if (light_tint, dark_tint) != (0.07, 0.12):
        fail("surface wash drifted from the quiet 7% / 12% tokens")

    light_base = (255, 255, 255)
    dark_base = (23, 33, 43)
    light_surface = blend(light_base, light, light_tint)
    dark_surface = blend(dark_base, dark, dark_tint)

    checks = (
        ("light accent on base", contrast(light, light_base), 3.0),
        ("light accent on wash", contrast(light, light_surface), 3.0),
        ("dark accent on base", contrast(dark, dark_base), 3.0),
        ("dark accent on wash", contrast(dark, dark_surface), 3.0),
        ("black text on light wash", contrast((0, 0, 0), light_surface), 12.0),
        ("white text on dark wash", contrast((255, 255, 255), dark_surface), 12.0),
    )
    for name, value, minimum in checks:
        if value < minimum:
            fail(f"{name} is {value:.2f}, below {minimum:.1f}")

    for name, base, surface in (
        ("light", light_base, light_surface),
        ("dark", dark_base, dark_surface),
    ):
        if max(abs(a - b) for a, b in zip(base, surface)) > 24:
            fail(f"{name} wash is stronger than the quiet-surface limit")

    cases = [1.0, 1.5, 2.0]
    widths = (160, 240, 320, 380, 480, 800, 1200)
    heights = (46, 54, 60, 120, 224)
    checked = 0
    for scale in cases:
        scaled_width = scaled(accent_width, scale)
        scaled_height = scaled(accent_height, scale)
        scaled_inset = scaled(inset, scale)
        scaled_step = scaled(step, scale)
        for area_width in widths:
            for area_height in (heights[0], heights[1]):
                for at_bottom in (True, False):
                    x, y, width, height = geometry(
                        area_width, area_height, at_bottom,
                        scaled_width, scaled_height, scaled_inset)
                    if width < 0 or height < 0:
                        fail(f"negative geometry at {scale}x {area_width}x{area_height}")
                    if x < 0 or x + width > area_width:
                        fail(f"horizontal overflow at {scale}x {area_width}x{area_height}")
                    if y < 0 or y + height > area_height:
                        fail(f"vertical overflow at {scale}x {area_width}x{area_height}")
                    if abs((x * 2 + width) - area_width) > 1:
                        fail(f"accent is not centered at {scale}x {area_width}x{area_height}")
                    if scaled_step * layers >= area_height:
                        fail(f"aura is taller than the surface at {scale}x {area_height}")
                    checked += 1
        narrow = geometry(160, 46, True, scaled_width, scaled_height, scaled_inset)
        if narrow[2] != min(scaled_width, 160 - 2 * scaled_inset):
            fail(f"narrow width is wrong at {scale}x")
        tiny = geometry(20, 5, True, scaled_width, scaled_height, scaled_inset)
        if tiny[3] != 0:
            fail(f"tiny surface should not paint an accent at {scale}x")

    check_paint_integration()
    print("BeyGram chat chrome static check")
    print(f"accent light: #{light[0]:02X}{light[1]:02X}{light[2]:02X} "
          f"on wash #{light_surface[0]:02X}{light_surface[1]:02X}{light_surface[2]:02X} "
          f"contrast {contrast(light, light_surface):.2f}:1")
    print(f"accent dark:  #{dark[0]:02X}{dark[1]:02X}{dark[2]:02X} "
          f"on wash #{dark_surface[0]:02X}{dark_surface[1]:02X}{dark_surface[2]:02X} "
          f"contrast {contrast(dark, dark_surface):.2f}:1")
    print(f"ideal black/white contrast (not status text): light {contrast((0, 0, 0), light_surface):.2f}:1, "
          f"dark {contrast((255, 255, 255), dark_surface):.2f}:1")
    print(f"aura reach: {aura_reach:.0f}dp past a {inset:.0f}dp inset, "
          "clipped to the rounded surface")
    print("painter state: saved before the clip and restored afterwards")
    print(f"geometry cases checked: {checked} (scale 1x, 1.5x, 2x)")
    print("PASS")


if __name__ == "__main__":
    sys.exit(main())
