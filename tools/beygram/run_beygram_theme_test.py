#!/usr/bin/env python3
"""Build and run the BeyGram desktop token engine test with Qt 6 Gui.

The module under test (Telegram/SourceFiles/ui/beygram/beygram_theme.cpp) and
its standalone test (tools/beygram/test_beygram_theme.cpp) are compiled in a
temporary directory with the flags reported by pkg-config for Qt6Gui.

Requirements:
  * a C++20 compiler (the CXX environment variable selects it, default "c++");
  * pkg-config and Qt 6 Gui development files visible to it. On systems where
    Qt lives outside the default pkg-config search path, set PKG_CONFIG_PATH,
    for example:

      PKG_CONFIG_PATH=/mnt/data/qt-devel/pc \
          python3 tools/beygram/run_beygram_theme_test.py

Usage:
  python3 tools/beygram/run_beygram_theme_test.py

Exits with the compiler or test exit status.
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
    module_source = source_files / "ui/beygram/beygram_theme.cpp"
    test_source = ROOT / "tools/beygram/test_beygram_theme.cpp"
    with tempfile.TemporaryDirectory(prefix="beygram-theme-test-") as directory:
        executable = Path(directory) / "test-beygram-theme"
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
                str(module_source),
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
