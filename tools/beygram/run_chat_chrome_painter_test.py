#!/usr/bin/env python3
"""Build the real chat painter with distro Qt 6 Gui, without a desktop build."""
import os
import re
from pathlib import Path
import shlex
import subprocess
import tempfile

from check_chat_chrome import ROOT, style_value

TOKENS = (
    "beygramChromeAccentWidth",
    "beygramChromeAccentHeight",
    "beygramChromeAccentInset",
    "beygramChromeAccentAuraLayers",
    "beygramChromeAccentAuraStep",
    "beygramChromeAccentAuraOpacityLight",
    "beygramChromeAccentAuraOpacityDark",
)


def header_fixture_tokens():
    source = ROOT / "Telegram/SourceFiles"
    info = (source / "info/info.style").read_text(encoding="utf-8")
    chat = (source / "ui/chat/chat.style").read_text(encoding="utf-8")
    palette = (ROOT / "Telegram/lib_ui/ui/colors.palette").read_text(encoding="utf-8")
    definitions = dict(re.findall(r"^(\w+):\s*([#\w]+);", palette, re.M))
    definitions.update(dict(re.findall(r"^(historyStatus\w+):\s*(\w+);", chat, re.M)))

    def rgb(name):
        for _ in range(10):
            name = definitions[name]
            if re.fullmatch(r"#[a-fA-F0-9]{6}", name):
                return "0x" + name[1:]
        raise ValueError(f"unresolved color: {name}")

    height = re.search(r"^topBarHeight: (\d+)px;", info, re.M)[1]
    padding = re.search(r"^topBarArrowPadding: margins\([^\n]*?, (\d+)px\);", info, re.M)[1]
    return {
        "TopBarHeight": height,
        "StatusBottomPadding": padding,
        "TopBarBackground": rgb("topBarBg"),
        "StatusIdle": rgb("historyStatusFg"),
        "StatusActive": rgb("historyStatusFgActive"),
        "StatusTyping": rgb("historyStatusFgTyping"),
    }


def main():
    qt_flags = shlex.split(
        subprocess.check_output(["pkg-config", "--cflags", "--libs", "Qt6Gui"], text=True)
    )
    cxx = os.environ.get("CXX", "c++")
    with tempfile.TemporaryDirectory(prefix="beygram-chat-painter-") as directory:
        root = Path(directory)
        header = root / "styles/style_chat.h"
        header.parent.mkdir()
        declarations = []
        for name in TOKENS:
            value, _ = style_value(name)
            rendered = str(int(value)) if value.is_integer() else repr(value)
            declarations.append(f"inline constexpr auto {name} = {rendered};")
        header.write_text(
            "#pragma once\nnamespace st {\n" + "\n".join(declarations) + "\n}\n",
            encoding="utf-8",
        )
        (root / "header_fixture_tokens.h").write_text(
            "#pragma once\nnamespace fixture {\n"
            + "\n".join(f"inline constexpr int {key} = {value};" for key, value in header_fixture_tokens().items())
            + "\n}\n",
            encoding="utf-8",
        )
        source_files = ROOT / "Telegram/SourceFiles"
        executable = root / "test-chat-chrome-painter"
        subprocess.run(
            [
                cxx,
                "-std=c++20",
                "-fPIC",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-I",
                str(root),
                "-I",
                str(source_files),
                str(source_files / "ui/chat/beygram_chat_chrome.cpp"),
                str(ROOT / "tools/beygram/test_chat_chrome_painter.cpp"),
                "-o",
                str(executable),
                *qt_flags,
            ],
            check=True,
        )
        subprocess.run([executable], check=True)


if __name__ == "__main__":
    main()
