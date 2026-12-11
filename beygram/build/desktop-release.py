"""Validate the DEV ZIP envelope and optionally create its signed-manifest payload."""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import struct
import zipfile


ASSET = "BeyGram-win64-portable.zip"
STAMP = "beygram-build.json"
HELPER = "modules/x64/TelegramWidgetHelper.exe"
D3D_COMPILER = "modules/x64/d3d/d3dcompiler_47.dll"
REQUIRED = {"BeyGram.exe", "LICENSE", "LEGAL", STAMP, HELPER, D3D_COMPILER}
SAFE_COMPONENT = re.compile(r"[A-Za-z0-9._ -]+")


def verify_amd64(archive: zipfile.ZipFile, name: str) -> None:
    with archive.open(name) as stream:
        header = stream.read(64)
        if len(header) != 64 or header[:2] != b"MZ":
            raise ValueError(f"{name}: not a PE image")
        offset = struct.unpack_from("<I", header, 60)[0]
        if not 64 <= offset < 1_048_576:
            raise ValueError(f"{name}: invalid PE header offset")
        stream.seek(offset)
        if stream.read(6) != b"PE\0\0\x64\x86":
            raise ValueError(f"{name}: not x86-64")


def verify(path: Path, source: str, build: int) -> dict:
    if path.name != ASSET or not re.fullmatch(r"[a-f0-9]{40}", source):
        raise ValueError("Invalid asset name or source SHA")
    if not 1 <= build <= 999_999_999_999_999:
        raise ValueError("Invalid DEV build number")
    with zipfile.ZipFile(path) as archive:
        seen = set()
        files = set()
        for entry in archive.infolist():
            raw = entry.filename.rstrip("/")
            parts = PurePosixPath(raw).parts
            if (not raw or raw != "/".join(parts) or not parts or
                any(not SAFE_COMPONENT.fullmatch(p) or p in {".", ".."} or
                    p.endswith((".", " ")) for p in parts) or
                (entry.external_attr >> 16) & 0o170000 == 0o120000):
                raise ValueError(f"Unsafe archive entry: {entry.filename!r}")
            lower = raw.casefold()
            if lower in seen:
                raise ValueError(f"Duplicate archive entry: {raw!r}")
            seen.add(lower)
            if any(p.casefold() in {"tdata", "settings", "logs", "telegram.exe", "updater.exe"}
                   for p in parts):
                raise ValueError(f"Unexpected data or upstream program: {raw!r}")
            if not entry.is_dir():
                files.add(raw)
        if not REQUIRED <= files:
            raise ValueError(f"Missing package members: {REQUIRED - files}")
        if archive.getinfo(STAMP).file_size > 1024:
            raise ValueError("Oversized build stamp")
        stamp = json.loads(archive.read(STAMP))
        if (type(stamp["build"]) is not int or stamp["build"] != build or
            stamp["channel"] != "dev" or stamp["source_sha"] != source or
            not re.fullmatch(r"\d{1,5}(\.\d{1,5}){3}", stamp["version"], re.ASCII)):
            raise ValueError("Stale or invalid DEV build stamp")
        for image in ("BeyGram.exe", HELPER, D3D_COMPILER):
            verify_amd64(archive, image)
        bad = archive.testzip()
        if bad:
            raise ValueError(f"CRC mismatch: {bad}")
    with path.open("rb") as stream:
        digest = hashlib.file_digest(stream, "sha256").hexdigest()
    return dict(schema=1, app="beygram-desktop", channel="dev", platform="win64",
                build=build, version=stamp["version"], tag=f"desktop-dev-{build}",
                asset=ASSET, size=path.stat().st_size, sha256=digest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("source")
    parser.add_argument("build", type=int)
    parser.add_argument("--manifest", type=Path)
    args = parser.parse_args()
    manifest = verify(args.archive, args.source, args.build)
    if args.manifest is not None:
        args.manifest.write_bytes((json.dumps(manifest, separators=(",", ":")) + "\n").encode())
    print(f"Verified package {manifest['tag']} ({manifest['sha256']})")
