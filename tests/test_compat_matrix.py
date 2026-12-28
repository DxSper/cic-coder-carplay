"""Offline checks for the public evidence matrix."""
import io
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import compat_matrix as matrix

SOURCE = (ROOT / "src/catalog.h").read_text(encoding="utf-8")
CSV = (ROOT / "docs/compatibility-reports.csv").read_text(encoding="utf-8-sig")
ROWS = list(matrix.reports(io.StringIO(CSV)))


class MatrixTest(unittest.TestCase):
    def test_snapshot_and_order(self):
        self.assertEqual(matrix.DOC.read_text(encoding="utf-8"),
                         matrix.render(reversed(ROWS), SOURCE))

    def test_scope_of_reports(self):
        page = matrix.render(ROWS, SOURCE)
        e = page.split("## E-series")[1].split("## F-series")[0]
        self.assertIn("015_015_015 (absent)", e)
        self.assertIn("catalogue_refusal", e)
        self.assertIn("support remain unproven", e)
        self.assertNotIn("reported_working", e)
        self.assertIn("| carplay | - | F11-01 | - | - |", page)
        self.assertIn("| retrofit | - | - | - |", page)
        self.assertNotIn("unknown (listed)", page)
        self.assertIn("**F10** (bench validation only", page)
        self.assertIn("**F30** (coding survived a power cycle)", page)

    def test_plugin_report_is_not_stick_evidence(self):
        plugin = next(r for r in ROWS if r["report"] == "E87-01")
        page = matrix.render([plugin], SOURCE)
        coverage = page.split("## Feature evidence and gaps")[1].split("### Factory")[0]
        self.assertIn("| third_party_plugin | E87-01 | - | - | - |", coverage)
        self.assertEqual(coverage.count("E87-01"), 1)
        self.assertEqual((plugin["hmi_build"], plugin["cafd"], plugin["persistence"]),
                         ("unknown", "unknown", "unknown"))

    def test_retrofit_unknown_and_simulation(self):
        base = dict(ROWS[0], origin="retrofit", scenario="audio", vehicle="F30",
                    cafd="007_006_059", outcome="unknown", reference="a|b\nc")
        page = matrix.render([dict(base, report="R"), dict(base, report="S", evidence="qnx"),
                              dict(base, report="U", vehicle="unknown")], SOURCE)
        self.assertIn("| retrofit | - | R | U |", page)
        self.assertIn("| audio | - | R | U | S |", page)
        self.assertIn("007_006_059 (listed)", page)
        self.assertIn("a&#124;b c", page)

    def test_ledger_errors(self):
        header, row = CSV.splitlines()[:2]
        for data in ("wrong", header + "\nshort", "\n".join([header, row, row])):
            with self.assertRaises(ValueError):
                list(matrix.reports(io.StringIO(data)))

    def test_catalogue_boundaries(self):
        entries = matrix.catalog(SOURCE)
        self.assertEqual(sum(v[1] == "theorique" for v in entries.values()), 74)
        self.assertNotIn("015_015_015", entries)
        for data in ("", SOURCE.replace("006_003_008", "006_003_006"),
                     SOURCE.replace('"006_003_008"', "BAD_KEY")):
            with self.assertRaises(ValueError):
                matrix.catalog(data)

    def test_changed_evidence_requires_review(self):
        with self.assertRaises(ValueError):
            matrix.render([], SOURCE.replace("car acceptance pending", "changed"))


if __name__ == "__main__":
    unittest.main()
