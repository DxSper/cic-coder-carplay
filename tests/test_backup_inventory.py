"""Synthetic fixtures only. Run with python -I tests/test_backup_inventory.py."""
import json
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest


CLI = Path(__file__).resolve().parents[1] / "tools/backup_inventory.py"
tool = runpy.run_path(str(CLI))
add = tool["import_set"]
verify = tool["verify"]
ID = "a1" * 16
OTHER = "b2" * 16
MASTER = "Cod_Master_HMI.car.bin"
MIRROR = "Cod_Backup_HMI.car.bin"
SIG = "Signature.car.bin"


class InventoryTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        self.root = self.base / "archive"
        self.first = self.fixture(0)
        self.second = self.fixture(1)

    def fixture(self, index, mirror=True):
        path = self.base / f"set-{index}-{mirror}"
        path.mkdir()
        (path / "synthetic.json").write_text(json.dumps({"vehicle_id": ID, "generation": index}))
        (path / MASTER).write_bytes(bytes([index]) * 120)
        (path / SIG).write_bytes(b"s" * 132)
        if mirror:
            (path / MIRROR).write_bytes(b"m" * 120)
        return path

    def snapshot(self):
        return {p.relative_to(self.root): p.read_bytes() for p in self.root.rglob("*") if p.is_file()}

    def test_append_and_baseline_preservation(self):
        head = add(self.root, ID, 0, self.first)["head"]
        before = self.snapshot()
        with self.assertRaises(FileExistsError):
            add(self.root, ID, 0, self.first)
        result = add(self.root, ID, 1, self.second, head)
        self.assertEqual(result, verify(self.root, ID, 1, result["head"]))
        self.assertEqual([r["role"] for r in result["inventory"]], ["baseline", "snapshot"])
        self.assertEqual(result["inventory"][1]["previous"], head)
        self.assertNotEqual(head, result["head"])
        for path, data in before.items():
            self.assertEqual((self.root / path).read_bytes(), data)
        with self.assertRaises(ValueError):
            add(self.root, ID, 1, self.second, head)

    def test_wrong_identity_generation_or_pin(self):
        head = add(self.root, ID, 0, self.first)["head"]
        before = self.snapshot()
        for identity, generation, pin in [(OTHER, 0, head), (ID, 1, head), (ID, 0, "0"*64)]:
            with self.assertRaises(ValueError):
                verify(self.root, identity, generation, pin)
        for args in [(OTHER, 1, self.second, head), (ID, 1, self.first, head),
                     (ID, 2, self.fixture(2), head), (ID, 1, self.second, "bad")]:
            with self.assertRaises(ValueError):
                add(self.root, *args)
        self.assertEqual(before, self.snapshot())

    def test_mirror_optional_but_stable(self):
        head = add(self.root, ID, 0, self.fixture(0, False))["head"]
        with self.assertRaises(ValueError):
            add(self.root, ID, 1, self.second, head)
        add(self.root, ID, 1, self.fixture(1, False), head)

    def test_corrupt_baseline_blocks_append(self):
        head = add(self.root, ID, 0, self.first)["head"]
        for name in (MASTER, SIG, MIRROR, "manifest.json"):
            path = self.root / "00000000" / name
            original = path.read_bytes()
            path.write_bytes(b"x" * len(original))
            with self.assertRaises(ValueError):
                add(self.root, ID, 1, self.second, head)
            path.write_bytes(original)
        self.assertFalse((self.root / "00000001").exists())

    def test_incomplete_or_extra(self):
        (self.first / SIG).write_bytes(b"x")
        with self.assertRaises(ValueError):
            add(self.root, ID, 0, self.first)
        (self.first / SIG).write_bytes(b"x" * 132)
        (self.first / "extra").mkdir()
        with self.assertRaises(ValueError):
            add(self.root, ID, 0, self.first)
        self.assertFalse(self.root.exists())

    def test_strict_metadata(self):
        for value in ["false", "0.0", '1,"generation":0', '0,"extra":1']:
            (self.first / "synthetic.json").write_text(
                '{"vehicle_id":"' + ID + '","generation":' + value + '}')
            with self.assertRaises(ValueError):
                add(self.root, ID, 0, self.first)
        with self.assertRaises(ValueError):
            add(self.root, "../invalid", 0, self.first)
        self.assertFalse(self.root.exists())

    def test_cli_and_truncation(self):
        def run(*args):
            return subprocess.run([sys.executable, "-I", CLI, *args], capture_output=True, text=True)
        initial = run("init", self.root, ID, "0", self.first)
        self.assertEqual(initial.returncode, 0, initial.stderr)
        head = json.loads(initial.stdout)["head"]
        appended = run("append", self.root, ID, "1", self.second, "--head", head)
        self.assertEqual(appended.returncode, 0, appended.stderr)
        args = ("verify", self.root, ID, "1", "--head", json.loads(appended.stdout)["head"])
        self.assertEqual(run(*args).stdout, appended.stdout)
        (self.root / "00000001").rename(self.base / "detached")
        failure = run(*args)
        self.assertEqual(failure.returncode, 1)
        self.assertEqual(failure.stdout, "")
        self.assertNotIn(str(self.base), failure.stderr)


if __name__ == "__main__":
    unittest.main()
