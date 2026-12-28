"""Synthetic fixtures only. No local PSdZData installation required."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

CLI = Path(__file__).resolve().parents[1] / "tools/f9_inventory.py"
HEADER = "version,bytes,SHA256,SVS,REMOTE_HMI,A4A,A4A_REMOTE_APPS,TERMINAL_UI,CONNECTED_DRIVE\n"


class InventoryTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.old = root / "PRIVATE_OLD"
        self.new = root / "PRIVATE_NEW"
        self.csv = root / "PRIVATE_HISTORY.csv"
        self.old.mkdir()
        self.new.mkdir()

    def run_cli(self, *args, error=False):
        result = subprocess.run([sys.executable, "-I", "-B", str(CLI), *args],
                                text=True, capture_output=True, timeout=10)
        self.assertEqual(result.returncode, 2 if error else 0, result.stderr)
        self.assertNotIn("PRIVATE", result.stdout + result.stderr)
        if error:
            self.assertEqual(result.stdout, "")
        else:
            return json.loads(result.stdout)

    def put(self, folder, version, data=b"PRIVATE"):
        (folder / ("CAFD_000000F9.caf." + version)).write_bytes(data)

    def test_comparison(self):
        for folder in (self.old, self.new):
            self.put(folder, "006_003_006")
            self.put(folder, "004_010_005.bak")
            (folder / "cafd_000000fa.caf.004_010_006").write_bytes(b"other")
        self.put(self.old, "005_018_008", b"a")
        self.put(self.new, "005_018_008", b"b")
        self.put(self.old, "005_018_011", b"a")
        self.put(self.new, "005_018_011", b"ab")
        self.put(self.old, "007_009_009")
        self.put(self.new, "007_009_109")
        report = self.run_cli(self.old, self.new)
        self.assertEqual(report["before"]["count"], 4)
        self.assertNotIn("006_003_006", report["before"]["outside_catalog"])
        diff = report["comparison"]
        self.assertEqual(diff["added"], ["007_009_109"])
        self.assertEqual(diff["removed"], ["007_009_009"])
        self.assertEqual(diff["unchanged_count"], 1)
        self.assertEqual(diff["changed"]["005_018_008"], {"sha256": {
            "before": hashlib.sha256(b"a").hexdigest(), "after": hashlib.sha256(b"b").hexdigest()}})
        self.assertEqual(diff["changed"]["005_018_011"]["bytes"], {"before": 1, "after": 2})

    def test_historical_names_require_matching_metadata(self):
        digest = hashlib.sha256(b"PRIVATE").hexdigest()
        rows = [HEADER]
        for version, count in [("004_010_005", 1), ("005_018_008", 5), ("007_009_009", 0)]:
            self.put(self.old, version)
            self.put(self.new, version, b"changed")
            states = ["documented"] * count + ["unlisted"] * (6 - count) if count else ["UNKNOWN"] * 6
            rows.append(f"{version},7,{digest}," + ",".join(states) + "\n")
        self.csv.write_text("".join(rows), encoding="utf-8-sig")
        report = self.run_cli(self.old, self.new, "--history", self.csv)
        old = report["before"]
        self.assertEqual(old["review_counts"], {"A": 1, "D": 1, "U": 1})
        self.assertEqual(old["focus"]["004_"], ["004_010_005"])
        self.assertEqual(old["files"]["005_018_008"]["names"]["CONNECTED_DRIVE"], "unlisted")
        self.assertEqual(set(old["files"]["007_009_009"]["names"].values()), {"unknown"})
        self.assertEqual(report["after"]["history_counts"], {"mismatch": 3})
        for entry in report["after"]["files"].values():
            self.assertNotIn("names", entry)
            self.assertNotIn("review_group", entry)
        self.csv.write_text("".join(rows + rows[1:]), encoding="utf-8")
        self.run_cli(self.old, "--history", self.csv, error=True)

    def test_single_and_identical(self):
        self.put(self.old, "005_018_008")
        report = self.run_cli(self.old)
        self.assertNotIn("comparison", report)
        self.assertEqual(report["before"]["review_counts"], {"unverified": 1})
        self.assertEqual(self.run_cli(self.old, self.old)["comparison"],
                         {"added": [], "removed": [], "changed": {}, "unchanged_count": 1})

    def test_no_partial_results(self):
        self.put(self.old, "004_010_005")
        self.run_cli(self.old, self.new, error=True)
        self.run_cli(self.old, "--history", self.csv, error=True)
        self.csv.write_text("version\n", encoding="utf-8")
        self.run_cli(self.old, "--history", self.csv, error=True)


if __name__ == "__main__":
    unittest.main()
