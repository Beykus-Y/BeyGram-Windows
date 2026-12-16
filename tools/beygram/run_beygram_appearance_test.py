#!/usr/bin/env python3
"""Compile and run the BeyGram custom colours engine test with Qt 6.

Compiles Telegram/SourceFiles/ui/beygram/beygram_theme.cpp and
beygram_appearance.cpp with tools/beygram/test_beygram_appearance.cpp using
the compiler flags reported by pkg-config for Qt6Gui. Requires a C++20
compiler (CXX, default "c++"), pkg-config and Qt 6 Gui development files.
"""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]


def main():
    qt_flags = shlex.split(
        subprocess.check_output(
            ["pkg-config", "--cflags", "--libs", "Qt6Gui"],
            text=True,
        )
    )
    cxx = os.environ.get("CXX", "c++")
    source_files = ROOT / "Telegram/SourceFiles"
    modules = [
        source_files / "ui/beygram/beygram_theme.cpp",
        source_files / "ui/beygram/beygram_appearance.cpp",
    ]
    test_source = ROOT / "tools/beygram/test_beygram_appearance.cpp"
    with tempfile.TemporaryDirectory(prefix="beygram-appearance-test-") as directory:
        executable = Path(directory) / "test-beygram-appearance"
        subprocess.run(
            [
                cxx,
                "-std=c++20",
                "-fPIC",
                "-Wall",
                "-Wextra",
                "-Werror",
                "-I",
                str(source_files),
                *map(str, modules),
                str(test_source),
                "-o",
                str(executable),
                *qt_flags,
            ],
            check=True,
        )
        subprocess.run([executable], check=True)


if __name__ == "__main__":
    main()
