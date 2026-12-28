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
INSTALLER = b"=== instmenu cpl\r\n"
INACTIVE = b"support: codingtool: codingtool set  gHMI fREMOTE_HMI vNICHT_AKTIV # 0x0\r\n"
ACTIVE = b"support: codingtool: codingtool set gHMI fREMOTE_HMI vAKTIV # 0x1\n"
UNSUPPORTED = b"support: CIC Unsupported\r\n"
SUPPORTED = b"support: CIC Supported\n"


class ReportTest(unittest.TestCase):
    def run_log(self, data: bytes | None, *options: str) -> subprocess.CompletedProcess[str]:
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "PRIVATE_INPUT.txt"
            if data is not None:
                path.write_bytes(data)
            result = subprocess.run([sys.executable, "-I", "-B", str(CLI), *options, str(path)],
                                    capture_output=True, text=True, timeout=10)
            self.assertNotIn("PRIVATE", result.stdout + result.stderr)
            return result

    def test_installer_sessions_are_not_coding_verdicts(self) -> None:
        log = (INSTALLER + b"display 1280x480\r\nPRIVATE\xff\n" + INACTIVE + UNSUPPORTED
               + INSTALLER + ACTIVE + SUPPORTED)
        result = self.run_log(log, "--instmenu")
        self.assertEqual(result.returncode, 0)
        self.assertEqual(result.stdout.splitlines(), [
            "1. INSTMENU REMOTE_HMI=inactive | coding compatibility=unknown",
            "2. INSTMENU REMOTE_HMI=active | coding compatibility=unknown",
        ])
        self.assertEqual(self.run_log(log).returncode, 1)

    def test_installer_keeps_build_and_profile_separate(self) -> None:
        start = INSTALLER + INACTIVE + UNSUPPORTED
        build = b"build: HmiMain B1107-501-1123S\n"
        profile = b"build: CarPlay's HmiMain profile B1107-501-1121A\r\n"
        result = self.run_log(start + build + profile + start + profile + start + build,
                              "--instmenu")
        self.assertEqual(result.returncode, 0)
        first, second, third = result.stdout.splitlines()
        self.assertIn("build=B1107-501-1123S | profile=B1107-501-1121A", first)
        self.assertIn("build=unknown | profile=B1107-501-1121A", second)
        self.assertIn("build=B1107-501-1123S | profile=unknown", third)
        self.assertEqual(result.stdout.count("coding compatibility=unknown"), 3)

    def test_installer_does_not_export_ambiguous_or_unrelated_identifiers(self) -> None:
        start = INSTALLER + ACTIVE + SUPPORTED
        build = b"build: HmiMain B1107-501-1123S\n"
        log = (start + build + build.replace(b"1123S", b"1121A")
               + b"build: CarPlay's HmiMain profile B1107-501-1121A PRIVATE\n"
               + b"=== instmenu aa\n" + build + start + b"build: HmiMain PRIVATE\n")
        result = self.run_log(log, "--instmenu")
        self.assertEqual(result.returncode, 0)
        self.assertEqual(len(result.stdout.splitlines()), 2)
        self.assertNotIn("B1107", result.stdout)
        self.assertNotIn("PRIVATE", result.stdout + result.stderr)

    def test_full_installer_names_distinguish_same_profile(self) -> None:
        start = INSTALLER + INACTIVE + UNSUPPORTED
        prefix = b"build: HmiMain CIC_L6_1107_Release B1107-501-1121A Build 11"
        l6 = prefix + b" - Rev:58135(+LC)  2011/05/20 08:30:08\r\n"
        l5 = l6.replace(b"L6", b"L5").replace(b"Build 11", b"Build 12")
        profile = b"build: CarPlay's HmiMain profile B1107-501-1121A\n"
        log = (start + l6 + profile + start + l5 + profile + start + l6 + l5
               + start + prefix + b" PRIVATE\n")
        result = self.run_log(log, "--instmenu")
        self.assertEqual(result.returncode, 0)
        first, second, conflict, invalid = result.stdout.splitlines()
        self.assertIn("build=B1107-501-1121A | profile=B1107-501-1121A | variant=L6-11", first)
        self.assertIn("variant=L5-12", second)
        self.assertIn("variant=unknown", conflict)
        self.assertNotIn("variant=", invalid)
        self.assertNotIn("PRIVATE", result.stdout)
        self.assertNotIn("58135", result.stdout)

    def test_installer_needs_one_consistent_read_per_session(self) -> None:
        for sample in (
            UNSUPPORTED, INACTIVE + INSTALLER + UNSUPPORTED,
            INACTIVE + ACTIVE + SUPPORTED, INACTIVE + INACTIVE + UNSUPPORTED,
            INACTIVE + b"support: codingtool exit 1\n" + UNSUPPORTED,
            INACTIVE.replace(b"0x0", b"0x1") + UNSUPPORTED,
            INACTIVE.rstrip() + b" PRIVATE\n" + UNSUPPORTED,
            INACTIVE + SUPPORTED, ACTIVE + UNSUPPORTED, INACTIVE,
        ):
            with self.subTest(sample=sample):
                result = self.run_log(INSTALLER + sample, "--instmenu")
                self.assertEqual(result.returncode, 1)
                self.assertNotIn("REMOTE_HMI=", result.stdout)
        self.assertEqual(self.run_log(None, "--instmenu").returncode, 2)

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
