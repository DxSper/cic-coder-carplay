"""Synthetic fiab records only. Run with python -I -B tests/test_endurance.py."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import endurance

HEADER = "boot to HMIReady 12 s\nHmiMain pid ['42']\n"
STAT = "threads 2 fds 3 heap_used 100 heap_arena 120 free_kb 90 cpu_ms 55"
IO = ("IO /private/file opens 1 writes 2 bytes 500 fsync 1\n"
      "IO renames 0 unlinks 0 mkdirs 0 truncs 0\n")


def lot(spec="calls=3,500"):
    name, args = spec.split("=")
    n = int(args.split(",")[0])
    if name == "idle":
        body = f"idle {n} s: STAT {STAT} -> STAT {STAT}\n"
    elif name == "plug":
        body = f"plug before STAT {STAT}\n"
        body += "".join(f"C {i+1} mounted 1 STAT {STAT}\n" for i in range(n))
        body += f"plug after STAT {STAT}\n"
    else:
        body = f"{name} BEFORE {STAT}\n"
        body += "".join(f"C {i+1} ok 1 up_ms 20 down_ms 30 {STAT} | text | \n" for i in range(n))
        body += f"AFTER {STAT}\n"
    return body + IO + f"STEP {spec} took {n} s; disk KB +0.0, files +0 \n"


def log(*steps):
    return HEADER + "".join(lot(step) for step in steps) + "END ok\n"


class EnduranceTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.file = Path(folder.name) / "res-test.txt"
        self.base = self.file.with_name("res-base.txt")

    def test_repeated_steps_and_io(self):
        plan = ["idle=300", "cycles=4,200", "idle=600"] + ["calls=3,500"]*3 + ["usb=2,200"]*2 + ["plug=2"]
        result = endurance.analyze(log(*plan).encode(), plan)
        self.assertEqual(result["errors"], [])
        self.assertEqual(result["observed_rows"], dict(cycles=4, calls=9, usb=4, plug=2))
        self.assertEqual(result["longest_idle_s"], 600)
        self.assertEqual(result["vm_io"]["bytes"], 4500)
        self.assertEqual(result["vm_io"]["writes"], 18)
        self.assertIsNone(result["physical_write_bytes"])
        self.assertNotIn("private", json.dumps(result))
        self.assertEqual(result["drift"], [])

    def test_invalid_evidence(self):
        plan = ["calls=3,500", "plug=2"]
        good = log(*plan)
        for bad in (good[:-7], good+good, good.replace("C 2 ok", "C 1 ok"),
                    good.replace("C 2 ok", "C 4 ok"), good.replace("ok 1", "ok 0"),
                    good.replace("mounted 1", "mounted 0"), good.replace("IO renames", "renames"),
                    good.replace("C 2 ok 1", "C 2 mounted 1"),
                    good.replace("AFTER", "lost"), good.replace("C 2 ok", HEADER+"C 2 ok"),
                    good.replace("END", "SKIPPED\nEND"), good.replace("END", "FAILED crash\nEND"),
                    log(*plan[::-1]), log(plan[0]), log(*plan, plan[-1]),
                    good.replace("cpu_ms 55", "cpu_ms 60", 1)):
            self.assertTrue(endurance.analyze(bad.encode(), plan)["errors"])

    def test_drift_within_and_between_lots(self):
        data = log("cycles=3,200").replace("down_ms 30 threads 2", "down_ms 30 threads 4", 1)
        data = data.replace("fds 3", "fds 5", 1)
        self.assertEqual(set(endurance.analyze(data.encode())["drift"]), {"threads", "fds"})
        body = "".join(lot().replace("heap_used 100", f"heap_used {n}") for n in (100, 110, 120))
        result = endurance.analyze((HEADER+body+"END ok").encode())
        self.assertEqual(result["drift"], ["heap_used"])
        self.assertEqual(result["repeated_after"]["calls=3,500"]["heap_used"]["delta"], 20)

    def test_comparison(self):
        plan = ["calls=3,500"]
        self.file.write_text(log(*plan))
        def compare(same=True):
            return endurance.report([self.file], plan, self.base, same)
        self.assertIsNone(compare()["comparison"])
        self.base.write_text(log(*plan))
        self.assertIn("duplicate run", compare()["runs"][1]["errors"])
        self.base.write_text(log("calls=3,200"))
        self.assertIsNone(compare()["comparison"])
        self.base.write_text(log(*plan).replace("took 3", "took 4"))
        self.assertIsNone(compare(False)["comparison"])
        self.assertEqual(compare()["comparison"][0]["seconds_delta"], -1)

    def test_thresholds_and_physical_evidence(self):
        plan = ["cycles=1000,200", "calls=500,500", "idle=43200"]
        self.file.write_text(log(*plan))
        self.base.write_text(log(*plan).replace("took 500", "took 501"))
        result = endurance.report([self.file], plan, self.base, True)
        self.assertFalse(result["release_ok"])
        self.assertEqual(len(result["blocked"]), 1)
        self.assertIn("135", result["blocked"][0])
        self.file.write_text(log("cycles=999,200", "calls=499,500", "idle=21600", "idle=21600"))
        reasons = " ".join(endurance.report([self.file])["blocked"])
        for token in ("131", "132", "500 simulated", "137", "138"):
            self.assertIn(token, reasons)

    def test_cli(self):
        for flags, code in (([], 0), (["--gate"], 1)):
            result = subprocess.run([sys.executable, "-I", "-B", str(ROOT/"tools/endurance.py"),
                                     str(self.file), *flags], capture_output=True, text=True, timeout=10)
            self.assertEqual(result.returncode, code, result.stderr)
            self.assertTrue(json.loads(result.stdout)["runs"][0]["errors"])


if __name__ == "__main__":
    unittest.main()
