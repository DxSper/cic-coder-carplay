"""Use only synthetic folders and simulated drive formats."""
from contextlib import redirect_stdout
import io
import subprocess
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import stick_assistant as assistant


class StickAssistantTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.add("copie_scr.sh", "dx/dxmenu", "CFW/remotehmi_writer")
        (self.root / "VERSION").write_bytes(b"2027.1.43\r\n")

    def add(self, *names):
        for name in names:
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"fixture")

    def check(self, code, *args, fmt="FAT32"):
        output = io.StringIO()
        with patch.object(assistant, "filesystem", return_value=fmt), redirect_stdout(output):
            result = assistant.main([str(self.root), *args])
        self.assertEqual(result, code, output.getvalue())
        return output.getvalue()

    def test_diagnostic_and_mixed_payloads(self):
        self.root /= "probe"
        subprocess.run([sys.executable, "-I", "-B", Path(assistant.__file__).with_name("make_key.py"),
                        "--diagnostic", "--out", self.root], check=True)
        self.assertIn("No writer or installer", self.check(0))
        self.add("DXNATIVE.TXT")
        self.check(0)
        self.check(1, fmt="exFAT")
        self.check(1, "--expected-version", "1.2.3")
        for item in ("dx/dxmenu", "CFW/remotehmi_writer"):
            self.add(item)
            self.assertIn("Mixed", self.check(1))
            (self.root / item).unlink()
        (self.root / "CFW").rmdir()
        launcher = self.root / "copie_scr.sh"
        original = launcher.read_bytes()
        launcher.write_bytes(bytes([original[0] ^ 1]) + original[1:])
        self.assertIn("differ", self.check(1))

    def test_staging_folder_and_no_marker(self):
        self.assertIsNone(assistant.filesystem(self.root))
        text = self.check(0, "--expected-version", "v2027.1.43", fmt=None)
        self.assertIn("2027.1.43", text)
        self.assertIn("unknown", text)
        self.assertIn("FAT32", text)
        self.assertIn("Menu review", text)
        self.assertNotIn("Apply coding", text)
        self.assertNotIn("Install both", text)

    def test_wrong_format_and_version(self):
        text = self.check(1, "--expected-version", "1.2.3", fmt="exFAT")
        self.assertIn("exFAT", text)
        self.assertIn("Version mismatch", text)
        self.assertIn("FAT32", text)

    def test_missing_or_untrusted_version(self):
        version = self.root / "VERSION"
        version.rename(self.root / "other")
        self.assertIn("missing or invalid", self.check(1))
        for value in (b"", b"bad\xff", b"hidden\n1.2.3", b"1.2.3" + b" " * 200):
            version.write_bytes(value)
            text = self.check(1)
            self.assertIn("missing or invalid", text)
            self.assertNotIn("hidden", text)

    def test_nested_or_empty_files(self):
        self.add("nested/copie_scr.sh")
        (self.root / "copie_scr.sh").write_bytes(b"")
        text = self.check(1)
        self.assertIn("copie_scr.sh", text)
        self.assertIn("top level", text)
        self.assertNotIn("Possible modes", text)

    def test_modes_and_no_changes(self):
        self.add("carplay/install.sh", "CPL/install.sh", "CPL/libcicplay.so", "CPL/CPPlugin.so")
        self.assertIn("CarPlay", self.check(0))
        self.add("AAP/install.sh")
        self.assertIn("Incomplete Android Auto", self.check(1))
        self.add("AAP/libcicaa.so", "AAP/AAPlugin.so")
        (self.root / "CFW/fsprobe_write.marker").touch()

        def snapshot():
            return {p: (p.stat().st_mtime_ns, p.read_bytes() if p.is_file() else None)
                    for p in self.root.rglob("*")}

        before = snapshot()
        text = self.check(0)
        self.assertEqual(snapshot(), before)
        for label in ("Apply coding", "Install both", "Android Auto", "CarPlay"):
            self.assertIn(label, text)

    def test_missing_root(self):
        self.root /= "missing"
        self.assertIn("existing folder", self.check(1))
        self.assertFalse(self.root.exists())

    def test_linked_path_rejected(self):
        original = Path.lstat

        def fake_lstat(path):
            if path == self.root / "AAP":
                return SimpleNamespace(st_mode=0o040755, st_file_attributes=0x400)
            return original(path)

        with patch.object(Path, "lstat", fake_lstat):
            self.assertIn("without links", self.check(1))


if __name__ == "__main__":
    unittest.main()
