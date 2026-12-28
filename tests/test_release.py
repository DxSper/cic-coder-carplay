"""Exercise the two CLIs in a synthetic checkout with inert byte strings."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest
import zipfile


def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def contents(root):
    return {p.relative_to(root).as_posix(): p.read_bytes()
            for p in root.rglob("*") if p.is_file()}


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name).resolve()
        self.repo = self.base / "fixture"
        self.key = self.repo / "key"
        tools = self.repo / "tools"
        tools.mkdir(parents=True)
        for script in ("make_key.py", "make_release.py", "encdec_sh.py"):
            shutil.copyfile(Path(__file__).resolve().parents[1] / "tools" / script, tools / script)
        for name in ("dx/dxmenu", "CFW/remotehmi_writer"):
            write(self.key / name, name.encode())
            write(self.repo / "out" / Path(name).name, name.encode())
        write(self.repo / "src/copie_scr.src.sh", b"fixture")
        write(self.key / "CPL/install.sh", b"public")
        write(self.key / "dx/support.sh", b"offline support")
        write(self.key / "CPLSET/logs.on", b"developer only")
        for name in ("MFI/identity.pk8", "MFI/certificate.p7b", "MFI/SOURCE.txt",
                     "CPL/.env", "BACKUP/private.pem", "CFW/fsprobe_write.marker"):
            write(self.key / name, b"excluded")

    def build(self, tool, folder, *args, success=True):
        out = self.base / folder
        cmd = [sys.executable, "-B", self.repo / "tools" / f"make_{tool}.py", "--out", out]
        if tool == "release":
            cmd.extend(["--version", "1.2.3"])
        result = subprocess.run([*cmd, *args], cwd=self.repo, capture_output=True)
        self.assertEqual(result.returncode == 0, success, result.stderr)
        return out

    def test_public_reproducibility(self):
        key = contents(self.build("key", "first"))
        self.assertEqual(set(key), {"dx/dxmenu", "CFW/remotehmi_writer",
                                    "CPL/install.sh", "copie_scr.sh", "dx/support.sh"})
        first = self.build("release", "a")
        os.utime(self.key / "CPL/install.sh", (1000000000, 1000000000))
        write(self.key / "MFI/identity.pk8", b"changed")
        self.assertEqual(key, contents(self.build("key", "second")))
        self.assertEqual(contents(first), contents(self.build("release", "b")))
        archive = first / "cic-coder-carplay-stick-v1.2.3.zip"
        digest = hashlib.sha256(archive.read_bytes()).hexdigest()
        self.assertEqual((first / "SHA256SUMS").read_bytes(),
                         f"{digest}  {archive.name}\n".encode())
        self.assertIn(digest, (first / "build-log.txt").read_text())
        with zipfile.ZipFile(archive) as z:
            self.assertEqual(z.namelist(), sorted(key))
            self.assertEqual({name: z.read(name) for name in key}, key)
            for info in z.infolist():
                self.assertEqual(info.date_time, (1980, 1, 1, 0, 0, 0))
                self.assertEqual(info.external_attr >> 16, 0o100644)

    def test_diagnostic_cannot_ship_install_or_coding_payloads(self):
        write(self.repo / "src/native_read.src.sh", b"reader launcher")
        normal = contents(self.build("key", "standard"))["copie_scr.sh"]
        write(self.repo / "out/dxmenu", b"not a usable menu build")
        self.build("key", "mix", "--diagnostic", "--mfi", self.base, success=False)
        for tool in ("key", "release"):
            self.build(tool, "bad-" + tool, "--diagnostic", "--arm", success=False)
        out = self.build("release", "probe", "--diagnostic")
        with zipfile.ZipFile(out / "cic-native-read-v1.2.3.zip") as z:
            self.assertEqual(z.namelist(), ["copie_scr.sh", "dx/native-read.sh"])
            self.assertEqual(z.read("dx/native-read.sh"), b"offline support")
            self.assertNotEqual(z.read("copie_scr.sh"), normal)
            self.assertEqual(z.read("copie_scr.sh"),
                             contents(self.build("key", "probe-files", "--diagnostic"))["copie_scr.sh"])
        write(self.key / "dx/support.sh", b"")
        self.build("release", "missing-reader", "--diagnostic", success=False)

    def test_local_only(self):
        local = self.base / "local"
        self.build("key", "missing", "--mfi", local, success=False)
        self.build("key", "bundled", "--mfi", self.key / "MFI", success=False)
        write(local / "certificate.p7b", b"synthetic A")
        write(local / "identity.pk8", b"")
        self.build("key", "empty", "--mfi", local, success=False)
        write(local / "identity.pk8", b"synthetic B")
        write(local / "SOURCE.txt", b"excluded")
        data = contents(self.build("key", "private", "--mfi", local))
        self.assertEqual({k: v for k, v in data.items() if k.startswith("MFI/")},
                         {"MFI/certificate.p7b": b"synthetic A", "MFI/identity.pk8": b"synthetic B"})
        self.build("release", "forbidden", "--mfi", local, success=False)

    def test_arm_is_explicit_and_build_must_match(self):
        out = self.build("release", "armed", "--arm")
        with zipfile.ZipFile(next(out.glob("*.zip"))) as z:
            self.assertTrue(z.read("CFW/fsprobe_write.marker").startswith(b"ARMED:"))
            self.assertFalse(any(n.startswith("MFI/") for n in z.namelist()))
        write(self.repo / "out/dxmenu", b"different")
        failed = self.build("release", "stale", success=False)
        self.assertFalse(any(failed.glob("*.zip")))


if __name__ == "__main__":
    unittest.main()
