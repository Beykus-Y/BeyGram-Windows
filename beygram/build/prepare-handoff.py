"""Pack the Windows DEV build inputs only; no source checkout, credentials or user files."""

import argparse
import hashlib
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import zipfile


MAX_ARCHIVE_BYTES = 8 * 1024**3
MAX_EXPANDED_BYTES = 36 * 1024**3
MAX_MEMBERS = 100_000
NEEDED = {
    "ThirdParty/python/pyvenv.cfg",
    "ThirdParty/python/Scripts/python.exe",
    "ThirdParty/NuGet/nuget.exe",
    "Libraries/win64/Qt-6.12.0/lib/cmake/Qt6/Qt6Config.cmake",
    "Libraries/win64/tdesktop_rust/out/lib/tdesktop_rust.lib",
    "Libraries/win64/tdesktop_rust/out/src/wallet_engine/wallet_engine.cpp",
}
RUST_INPUTS = {"tlottie", "wallet-engine", "tinyasr", "tinylid", "tmath", "tmarkdown"}
SUFFIXES = {".lib", ".a", ".exe", ".dll", ".h", ".hpp", ".inc", ".inl", ".cmake", ".pc", ".prl"}


def selected(name):
    parts = PurePosixPath(name).parts
    if len(parts) < 3 or any(s.casefold() in {".git", "__pycache__", "target"} for s in parts):
        return False
    if parts[:2] in {("ThirdParty", "python"), ("ThirdParty", "NuGet")}:
        return True
    if parts[:2] != ("Libraries", "win64") or len(parts) < 4:
        return False
    # The prepared Qt install is used, not its sources or build tree.
    if parts[2] == "qt_6.12.0":
        return False
    if parts[2] == "Qt-6.12.0" and not name.lower().endswith(".pdb"):
        return True
    if parts[2] in RUST_INPUTS or parts[2] == "nv-codec-headers":
        return True
    if parts[2:5] == ("tdesktop_rust", "out", "src"):
        return True
    return (any(p == "include" or p.startswith("objects-") for p in parts[2:-1])
            or PurePosixPath(name).suffix.lower() in SUFFIXES)


def validate_members(names):
    seen = set()
    for name in names:
        parts = PurePosixPath(name).parts
        if (name != "/".join(parts) or not selected(name) or
                any(p in {".", ".."} or p.endswith((" ", ".")) or
                    re.search(r'[\\:<>"|?*\x00-\x1f]', p) or
                    re.fullmatch(r"(?i)(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:[.].*)?", p)
                    for p in parts) or name.casefold() in seen):
            raise ValueError(f"Unexpected dependency archive member: {name!r}")
        seen.add(name.casefold())
    if not NEEDED <= set(names):
        raise ValueError(f"Dependency bundle is missing {sorted(NEEDED - set(names))!r}")
    if len(seen) > MAX_MEMBERS:
        raise ValueError("Too many dependency entries")


def pack(root, archive):
    members = {}
    expanded = 0
    inputs = ("ThirdParty/python", "ThirdParty/NuGet", "Libraries/win64")
    for dirname in inputs:
        for folder, dirs, files in os.walk(root / dirname):
            dirs[:] = [
                d for d in dirs if d.casefold() not in {".git", "target", "__pycache__"}
                and not (d == "qt_6.12.0" and Path(folder) == root / "Libraries/win64")
                and not Path(folder, d).is_symlink()
                and not (hasattr(Path, "is_junction") and Path(folder, d).is_junction())
            ]
            for leaf in files:
                source = Path(folder, leaf)
                name = source.relative_to(root).as_posix()
                if not selected(name):
                    continue
                metadata = source.lstat()
                if not stat.S_ISREG(metadata.st_mode):
                    raise ValueError(f"Expected a regular dependency file: {name!r}")
                members[name] = source
                expanded += metadata.st_size
    validate_members(list(members))
    if expanded > MAX_EXPANDED_BYTES:
        raise ValueError(f"Expanded dependency payload is too large: {expanded} B")
    archive.parent.mkdir(parents=True, exist_ok=True)
    if archive.exists() or archive.is_symlink():
        raise ValueError('Dependency handoff already exists')
    try:
        # Keep low compression CPU on the standard hosted runner. The prepared
        # binaries are linked only; most scratch work and Qt source aren't sent.
        with zipfile.ZipFile(archive, "x", zipfile.ZIP_DEFLATED, compresslevel=1,
                             strict_timestamps=False) as output:
            for name in sorted(members):
                output.write(members[name], name)
                if output.fp.tell() > MAX_ARCHIVE_BYTES:
                    raise ValueError('Packed dependency payload exceeds the budget')
        if archive.stat().st_size > MAX_ARCHIVE_BYTES:
            raise ValueError(f"Packed dependency payload is too large: {archive.stat().st_size} B")
    except Exception:
        archive.unlink(missing_ok=True)
        raise
    print(f"Prepared dependency archive: {len(members)} files, {expanded} expanded bytes, "
          f"{archive.stat().st_size} packed bytes", flush=True)


def restore(root, archive, expected):
    if not re.fullmatch(r"[a-f0-9]{64}", expected):
        raise ValueError("Missing or invalid prepared dependency digest")
    if archive.stat().st_size > MAX_ARCHIVE_BYTES:
        raise ValueError("Packed dependency payload exceeds the budget")
    with archive.open("rb") as stream:
        if hashlib.file_digest(stream, "sha256").hexdigest() != expected:
            raise ValueError("Prepared dependency digest does not match the same DEV run")
    for folder in ("ThirdParty", "Libraries"):
        if (root / folder).exists() or (root / folder).is_symlink():
            raise ValueError(f"Refusing to overwrite an existing dependency tree: {folder}")
    with zipfile.ZipFile(archive) as source:
        entries = source.infolist()
        validate_members([e.filename for e in entries])
        expanded = sum(e.file_size for e in entries)
        if (expanded > MAX_EXPANDED_BYTES or
                any(e.is_dir() or stat.S_ISLNK(e.external_attr >> 16) for e in entries)):
            raise ValueError("Unexpected archive expansion or link")
        # Reserve space for the C++ objects and final ZIP after extraction.
        if os.environ.get('GITHUB_ACTIONS') == 'true' and os.name == 'nt' and (
                shutil.disk_usage(root.parent).free < expanded + 8 * 1024**3):
            raise ValueError(f'Insufficient disk to unpack {expanded} B and compile on this runner')
        source.extractall(root)
    print(f"Restored and verified {len(entries)} prepared dependency files", flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("pack", "restore"))
    parser.add_argument("root", type=Path)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--sha256")
    args = parser.parse_args()
    if args.mode == "pack":
        pack(args.root.resolve(), args.archive)
    else:
        restore(args.root.resolve(), args.archive, args.sha256 or "")
