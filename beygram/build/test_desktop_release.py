import os
from pathlib import Path
import runpy
import struct
import tempfile
import unittest
import zipfile


release = runpy.run_path(str(Path(__file__).with_name("desktop-release.py")))
ASSET = release["ASSET"]
STAMP = release["STAMP"]
HELPER = release["HELPER"]
D3D_COMPILER = release["D3D_COMPILER"]
verify = release["verify"]
SOURCE = "1" * 40


def make_pe(machine):
    return b"MZ" + bytes(58) + struct.pack("<I4sH", 64, b"PE\0\0", machine)


class ValidateRelease(unittest.TestCase):
    def make_package(self, *, extra_name=None, machine=0x8664,
                     d3d_machine=0x8664, build=1):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        package = Path(temp.name) / ASSET
        with zipfile.ZipFile(package, "w") as archive:
            archive.writestr("BeyGram.exe", make_pe(machine))
            archive.writestr(HELPER, make_pe(0x8664))
            if d3d_machine is not None:
                archive.writestr(D3D_COMPILER, make_pe(d3d_machine))
            archive.writestr("LEGAL", "license")
            archive.writestr("LICENSE", "license")
            archive.writestr(STAMP, f'{{"build":{build},"version":"0.0.1.0","channel":"dev","source_sha":"{SOURCE}"}}')
            if extra_name:
                archive.writestr(extra_name, "not part of the package")
        return package

    def test_exact_package_emits_bound_manifest(self):
        package = self.make_package()
        data = verify(package, SOURCE, 1)
        self.assertEqual(data["tag"], "desktop-dev-1")
        self.assertEqual(data["size"], os.stat(package).st_size)
        self.assertEqual(data["asset"], ASSET)
        self.assertEqual(data["version"], "0.0.1.0")
        self.assertRegex(data["sha256"], r"^[0-9a-f]{64}$")

    def test_rejects_stale_build_or_wrong_source(self):
        package = self.make_package()
        for source, build in ((SOURCE, 2), ("2" * 40, 1)):
            with self.subTest(source=source, build=build):
                with self.assertRaisesRegex(ValueError, "stamp"):
                    verify(package, source, build)

    def test_rejects_other_executable_architecture(self):
        with self.assertRaisesRegex(ValueError, "x86-64"):
            verify(self.make_package(machine=0x014C), SOURCE, 1)

    def test_requires_bundled_x64_d3d_compiler(self):
        for byte_machine, message in ((None, "Missing package members"), (0x014C, "not x86-64")):
            with self.subTest(byte_machine=byte_machine):
                with self.assertRaisesRegex(ValueError, message):
                    verify(self.make_package(d3d_machine=byte_machine), SOURCE, 1)

    def test_rejects_profiles_other_updaters_and_unsafe_names(self):
        for name in ("tdATA/status", "Updater.exe", "modules/x64/TELEGRAM.EXE",
                     "modules/../../file", "/absolute", "beygram.EXE", "plugin.bin."):
            with self.subTest(name=name):
                with self.assertRaises(ValueError):
                    verify(self.make_package(extra_name=name), SOURCE, 1)


if __name__ == "__main__":
    unittest.main()
