"""Synthetic fixtures only. Never inspect a checkout's payloads."""
import hashlib
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from verify_stick import package_manifest, verify_manifest, verify_stick


class StickTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        root = Path(temp.name)
        self.stage = root / "stage"
        self.package = root / "release.zip"
        self.library = "CPL/libcicplay.so"
        self.files = {
            "copie_scr.sh": b"synthetic script",
            "dx/dxmenu": b"menu A",
            "CFW/remotehmi_writer": b"writer A",
            self.library: b"library A",
            "AAP/libcicaa.so": b"library B",
        }
        self.write_zip()
        for name, data in self.files.items():
            path = self.stage / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)

    def write_zip(self):
        with zipfile.ZipFile(self.package, "w", zipfile.ZIP_DEFLATED) as archive:
            for name, data in self.files.items():
                archive.writestr(name, data)

    def test_exact_copy(self):
        self.assertEqual(package_manifest(self.stage), package_manifest(self.package))
        self.assertEqual(verify_stick(self.package, self.stage), [])

    def test_missing_corrupt_mixed_and_extra(self):
        (self.stage / "copie_scr.sh").unlink()
        (self.stage / "dx/dxmenu").write_bytes(b"menu B")
        (self.stage / "CFW/remotehmi_writer").write_bytes(b"")
        (self.stage / "CFW/fsprobe_write.marker").write_bytes(b"unexpected")
        self.assertEqual(verify_stick(self.package, self.stage), [
            "changed: CFW/remotehmi_writer", "changed: dx/dxmenu",
            "extra: CFW/fsprobe_write.marker", "missing: copie_scr.sh",
        ])

    def test_selected_missing_then_swapped(self):
        path = self.stage / self.library
        path.unlink()
        self.assertEqual(verify_stick(self.package, self.stage), ["missing: " + self.library])
        path.write_bytes(self.files["AAP/libcicaa.so"])
        self.assertEqual(verify_stick(self.package, self.stage), ["changed: " + self.library])

    def test_snapshot_and_pin_detect_replacement_on_both_sides(self):
        baseline = package_manifest(self.package)
        name = "AAP/libcicaa.so"
        pin = hashlib.sha256(self.files[name]).hexdigest()
        self.assertEqual(verify_stick(self.package, self.stage, name, selected_sha256=pin), [])
        self.files[name] = b"library C"
        self.write_zip()
        (self.stage / name).write_bytes(self.files[name])
        self.assertEqual(verify_manifest(baseline, self.stage, name), ["changed: " + name])
        self.assertEqual(verify_stick(self.package, self.stage, name, selected_sha256=pin),
                         ["selected library digest mismatch: " + name])

    def test_missing_or_empty_on_both_sides(self):
        del self.files[self.library]
        (self.stage / self.library).unlink()
        self.write_zip()
        self.assertIn("missing selected library", verify_stick(self.package, self.stage)[0])
        self.files[self.library] = b""
        (self.stage / self.library).touch()
        self.write_zip()
        self.assertIn("empty selected library", verify_stick(self.package, self.stage)[0])

    def test_invalid_archive_names(self):
        for name in ("../outside", "DX/DXMENU", "dx/dxmenu/child", "C:/file"):
            with self.subTest(name=name):
                self.files[name] = b"invalid"
                self.write_zip()
                with self.assertRaises(ValueError):
                    verify_stick(self.package, self.stage)
                del self.files[name]


if __name__ == "__main__":
    unittest.main()
