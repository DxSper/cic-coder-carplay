"""Synthetic archive data only; no firmware fixtures."""
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import zipfile

CLI = Path(__file__).resolve().parents[1] / "tools/hmi_evidence.py"
HEADER = b"\x7fELF\x01\x01\x01" + bytes(9) + b"\x02\x00\x2a\x00"
SAMPLE = (HEADER + b"\0CIC_L6_1009_Release B1009-500-1019C Build 91\0"
          b"cafd_000000f9_005_018_005.fdl\0REMOTE_HMI\0va_REMOTE_HMI\0"
          b"CONNECTED_DRIVE_OTHER\0va_CONNECTED_DRIVE\0PRIVATE\0")


class EvidenceTest(unittest.TestCase):
    def report(self, image=SAMPLE, *, extra=False, delta=0, expected=1):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "PRIVATE.zip"
            with zipfile.ZipFile(path, "w") as archive:
                archive.writestr("outer/PRIVATE/HmiMain", image)
                archive.writestr("outer/PRIVATE/HMI.TXT",
                                 f"00000000 {len(image)+delta} flash:/bin/HmiMain\n")
                if extra:
                    archive.writestr("second/HmiMain", image)
            proc = subprocess.run([sys.executable, "-I", "-B", CLI, path],
                                  text=True, capture_output=True)
            self.assertEqual(proc.returncode, expected, proc.stderr)
            self.assertNotIn("PRIVATE", proc.stdout + proc.stderr)
            self.assertIn("coding=unknown", proc.stdout)
            return proc.stdout

    def test_exact_fields_only(self):
        line = self.report(expected=0)
        self.assertIn("variant=L6-91 fdl=005_018_005", line)
        self.assertIn("labels=REMOTE_HMI ccs_static=not_tested", line)

    def test_conflicting_evidence(self):
        self.report(extra=True)
        self.report(delta=1)
        self.report(SAMPLE + b"CIC_L6_1103_Release B1103-500-1048A Build 43\0")
        self.report(SAMPLE + b"cafd_000000f9_006_003_004.fdl\0")
        self.report(SAMPLE[4:])


if __name__ == "__main__":
    unittest.main()
