#!/usr/bin/env python3
"""Generate BeyGram Desktop image assets from the BeyGram Android logo.

Source of truth: BeyGram Android's app_logo.png (the launcher artwork).
The script writes the upstream Desktop asset files in place, so the Desktop
tree keeps its existing file names and the build needs no extra steps.

Usage:
    python beygram/branding/generate_assets.py
"""

import base64
import io
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[2]
SOURCE = Path(__file__).resolve().parent / "app_logo.png"
ART = ROOT / "Telegram" / "Resources" / "art"
ICONS = ROOT / "Telegram" / "Resources" / "icons"

# The mark is cyan/blue/white on a dark navy background. The background's
# blue channel stays below 90, the mark's is at 250+, so the blue channel is
# a clean separation line that also keeps the source antialiasing.
ALPHA_LOW = 95.0
ALPHA_HIGH = 215.0


def build_mark(source):
    """Return the B mark on transparency, cropped to its visible bounds."""
    rgb = source.convert("RGB")
    width, height = rgb.size
    source_pixels = rgb.load()
    alpha = Image.new("L", (width, height))
    alpha_pixels = alpha.load()
    for y in range(height):
        for x in range(width):
            value = source_pixels[x, y][2]
            scaled = int(round(255 * (value - ALPHA_LOW) / (ALPHA_HIGH - ALPHA_LOW)))
            alpha_pixels[x, y] = max(0, min(255, scaled))

    marks = Image.new("RGBA", (width, height))
    marks.paste(rgb, (0, 0), alpha)
    box = alpha.point(lambda v: 255 if v > 24 else 0).getbbox()
    if box is None:
        raise SystemExit("source logo has no visible mark")
    return marks.crop(box)


def fit(image, size, margin=0.0):
    target = int(round(size * (1.0 - 2 * margin)))
    ratio = target / max(image.size)
    resized = image.resize(
        (max(1, int(round(image.width * ratio))), max(1, int(round(image.height * ratio)))),
        Image.LANCZOS,
    )
    canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    canvas.paste(resized, ((size - resized.width) // 2, (size - resized.height) // 2), resized)
    return canvas


def silhouette(mark, size, margin=0.04, blur=0.0):
    mark = fit(mark, size, margin)
    alpha = mark.getchannel("A")
    if blur:
        alpha = alpha.filter(ImageFilter.GaussianBlur(blur))
    white = Image.new("RGBA", (size, size), (255, 255, 255, 0))
    white.putalpha(alpha)
    return white


def mono_mask(mark, size, margin=0.04, blur=0.0):
    """Opaque black/white mask for Telegram's MonoIcon style icons.

    MonoIcon::colorizeImage() reads the first colour byte as opacity for
    non-alpha icon masks, so transparent-white RGBA images become solid
    squares. Upstream style icons use opaque black backgrounds with white
    marks instead.
    """
    mark = fit(mark, size, margin)
    alpha = mark.getchannel("A")
    if blur:
        alpha = alpha.filter(ImageFilter.GaussianBlur(blur))
    return Image.merge("RGB", (alpha, alpha, alpha))


def save_png(image, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path, "PNG", optimize=True)
    print("wrote", path.relative_to(ROOT))


def scaled_icon(square, size):
    return square.resize((size, size), Image.LANCZOS)


def save_icon_set(square):
    sizes = {
        "icon16.png": 16,
        "icon16@2x.png": 32,
        "icon32.png": 32,
        "icon32@2x.png": 64,
        "icon48.png": 48,
        "icon48@2x.png": 96,
        "icon64.png": 64,
        "icon64@2x.png": 128,
        "icon128.png": 128,
        "icon128@2x.png": 256,
        "icon256.png": 256,
        "icon256@2x.png": 512,
        "icon512.png": 512,
        "icon512@2x.png": 1024,
        "icon_round512@2x.png": 1024,
    }
    for name, size in sizes.items():
        save_png(scaled_icon(square, size), ART / name)


def save_ico(square):
    sizes = [16, 24, 32, 48, 64, 128, 256]
    path = ART / "icon256.ico"
    square.save(path, "ICO", sizes=[(s, s) for s in sizes])
    print("wrote", path.relative_to(ROOT))


def svg_with_image(png, overlay=""):
    buffer = io.BytesIO()
    png.save(buffer, "PNG", optimize=True)
    encoded = base64.b64encode(buffer.getvalue()).decode("ascii")
    return (
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<svg width="16px" height="16px" viewBox="0 0 16 16" version="1.1" '
        'xmlns="http://www.w3.org/2000/svg" '
        'xmlns:xlink="http://www.w3.org/1999/xlink">\n'
        f'    <image x="0" y="0" width="16" height="16" '
        f'xlink:href="data:image/png;base64,{encoded}"/>\n'
        f"{overlay}"
        "</svg>\n"
    )


def main():
    if not SOURCE.exists():
        raise SystemExit(f"missing source logo: {SOURCE}")
    source = Image.open(SOURCE).convert("RGB")
    mark = build_mark(source)

    # Windows application icon: the launcher artwork itself.
    square = source.resize((1024, 1024), Image.LANCZOS).convert("RGBA")
    save_icon_set(square)
    save_ico(square)

    # In-app logo, tray icon, window icon.
    save_png(fit(mark, 256, margin=0.04), ART / "logo_256.png")
    save_png(fit(mark, 256), ART / "logo_256_no_margin.png")

    # Login cover: a white B watermark, tinted by introCoverPlaneTop.
    for scale, suffix in ((1, ""), (2, "@2x"), (3, "@3x")):
        save_png(
            mono_mask(mark, 96 * scale, margin=0.04),
            ICONS / f"intro_beygram_logo{suffix}.png",
        )

    # QR login centre: white mark on the accent circle.
    for scale, suffix in ((1, ""), (2, "@2x"), (3, "@3x")):
        save_png(
            mono_mask(mark, 35 * scale, margin=0.06),
            ICONS / f"intro_qr_plane{suffix}.png",
        )

    # Monochrome tray icons for the Windows notification area.
    tray = silhouette(mark, 64, margin=0.10)
    save_png(tray, ICONS / "tray_beygram.png")
    for name, overlay in (
        ("tray_monochrome.svg", ""),
        ("tray_monochrome_attention.svg", '    <circle class="error" fill="#f23c34" cx="3.9" cy="12.7" r="2.2"/>\n'),
        ("tray_monochrome_mute.svg", '    <circle fill="#888888" cx="3.9" cy="12.7" r="2.2"/>\n'),
    ):
        path = ICONS / name
        path.write_text(svg_with_image(tray, overlay), encoding="utf-8", newline="\n")
        print("wrote", path.relative_to(ROOT))


if __name__ == "__main__":
    sys.exit(main())