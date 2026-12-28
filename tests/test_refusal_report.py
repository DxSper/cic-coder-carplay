"""Exercise the public support report through its actual CLI."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

CLI = Path(__file__).resolve().parents[1] / "tools/refusal_report.py"
HEADER = b"56.21 === 0xSper dxmenu v2 cid=300 timeout=180s ===\r\n"
REFUSED = b"56.48 verdict=0 CAFD 015_015_015 NOT IN CATALOG - no action\r\n"
SCREEN = b"63.50 refusal display=0 elapsed=7.09s\r\n"
CHECK = b"63.65 caf_check=stable hmi_mirror=match\n"


class ReportTest(unittest.TestCase):
    def run_log(self, data: bytes | None) -> subprocess.CompletedProcess[str]:
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "PRIVATE_INPUT.txt"
            if data is not None:
                path.write_bytes(data)
            result = subprocess.run([sys.executable, "-I", "-B", str(CLI), str(path)],
                                    capture_output=True, text=True, timeout=10)
            self.assertNotIn("PRIVATE", result.stdout + result.stderr)
            return result

    def test_old_and_new_logs(self) -> None:
        result = self.run_log((HEADER + REFUSED + SCREEN) * 3 + CHECK)
        self.assertEqual(result.returncode, 0)
        rows = result.stdout.splitlines()
        self.assertEqual(len(rows), 3)
        self.assertEqual(rows[0], "1. CAFD 015_015_015 NOT IN CATALOG | display=shown elapsed=7.09s")
        self.assertNotIn("caf_check", rows[1])
        self.assertTrue(rows[2].endswith("caf_check=stable hmi_mirror=match"))

    def test_no_cross_session_or_raw_data(self) -> None:
        result = self.run_log(HEADER + REFUSED + b"56.50 PRIVATE\xff\n" + HEADER + SCREEN + CHECK)
        self.assertEqual(result.stdout.strip(), "1. CAFD 015_015_015 NOT IN CATALOG")
        result = self.run_log(REFUSED + SCREEN.replace(b"display=0", b"display=1")
                              + CHECK.rstrip() + b" PRIVATE\n")
        self.assertIn("display=failed", result.stdout)
        self.assertNotIn("caf_check", result.stdout)

    def test_invalid_or_missing(self) -> None:
        self.assertEqual(self.run_log(REFUSED.replace(b"015", b"999")).returncode, 1)
        self.assertEqual(self.run_log(REFUSED.rstrip() + b" PRIVATE\n").returncode, 1)
        self.assertEqual(self.run_log(None).returncode, 2)

    def test_clock_reset_without_next_header(self) -> None:
        # A partial log from a later boot must not complete an earlier report.
        with_screen = self.run_log(REFUSED + SCREEN + CHECK.replace(b"63.65", b"2.01"))
        self.assertEqual(with_screen.stdout.strip(),
                         "1. CAFD 015_015_015 NOT IN CATALOG | display=shown elapsed=7.09s")
        without_screen = self.run_log(REFUSED + SCREEN.replace(b"63.50", b"9.00") + CHECK)
        self.assertEqual(without_screen.stdout.strip(), "1. CAFD 015_015_015 NOT IN CATALOG")

    def test_same_tick_and_restart_without_header(self) -> None:
        result = self.run_log(REFUSED + SCREEN + CHECK.replace(b"63.65", b"63.50")
                              + REFUSED.replace(b"56.48", b"1.99") + SCREEN)
        self.assertEqual(result.returncode, 0)
        first, second = result.stdout.splitlines()
        self.assertIn("caf_check=stable", first)
        self.assertTrue(second.startswith("2. CAFD 015_015_015"))
        self.assertIn("display=shown", second)


if __name__ == "__main__":
    unittest.main()
