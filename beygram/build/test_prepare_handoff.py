from pathlib import Path
import hashlib
import runpy
import tempfile
import unittest
import zipfile


code = runpy.run_path(str(Path(__file__).with_name("prepare-handoff.py")))
NEEDED = code["NEEDED"]
pack = code["pack"]
restore = code["restore"]


class HandoffTest(unittest.TestCase):
    def make_dependencies(self, source):
        good = NEEDED | {
            "Libraries/win64/tinyasr/src/empty.rs",
            "Libraries/win64/tg_owt/include/needed.cfg",
            "Libraries/win64/breakpad/out/Release/exception_handler.lib",
        }
        unwanted = {
            "Libraries/win64/tinyasr/target/debug/old.lib",
            "Libraries/win64/qt_6.12.0/submodule/build/archive.lib",
            "Libraries/win64/tg_owt/out/unused.pdb",
            "ThirdParty/rust/cargo/private.toml",
        }
        for name in good | unwanted:
            p = source / name
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_bytes(b"" if name.endswith("empty.rs") else b"fixture")
        return good

    def test_roundtrip_keeps_needed_and_omits_scratch(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source, target, archive = root / "source", root / "target", root / "bundle.zip"
            expected = self.make_dependencies(source)
            pack(source, archive)
            digest = hashlib.sha256(archive.read_bytes()).hexdigest()
            with zipfile.ZipFile(archive) as cargo:
                self.assertEqual(set(cargo.namelist()), expected)
            restore(target, archive, digest)
            self.assertEqual({p.relative_to(target).as_posix() for p in target.rglob("*") if p.is_file()},
                             expected)
            self.assertEqual((target / "Libraries/win64/tinyasr/src/empty.rs").stat().st_size, 0)
            with self.assertRaisesRegex(ValueError, "overwrite"):
                restore(target, archive, digest)

    def test_rejects_bad_digest_and_path_before_unpacking(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            target, archive = root / "target", root / "bundle.zip"
            with zipfile.ZipFile(archive, "w") as payload:
                for name in NEEDED:
                    payload.writestr(name, "fixture")
                payload.writestr("ThirdParty/python/../../payload", "out of tree")
            with self.assertRaisesRegex(ValueError, "digest does not match"):
                restore(target, archive, "0" * 64)
            with self.assertRaisesRegex(ValueError, "Unexpected dependency archive member"):
                restore(target, archive, hashlib.sha256(archive.read_bytes()).hexdigest())
            self.assertFalse(target.exists())


if __name__ == "__main__":
    unittest.main()
