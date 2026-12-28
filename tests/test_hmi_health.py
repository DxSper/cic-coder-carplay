"""Offline tests, including a redacted excerpt from aa/evid/hmimain.txt."""

import json
import runpy
import subprocess
import sys
import unittest
from pathlib import Path


CLI = Path(__file__).resolve().parents[1] / "tools/hmi_health.py"
classify = runpy.run_path(str(CLI))["classify"]

# Omit shell commands, unrelated output, absolute paths and log prefixes.
HEADER = "     pid name                   sid  start time   utime  stime cutime cstime\r\n"
LIVE = HEADER + "  204835 sr/Hmi/bin/HmiMain       1 Jan 01 00:00  6.119  0.170  0.000  0.000\r\n"
EXIT = """Process[17]: 'HmiMain' terminated with code: 'EXIT_ERROR'
Process HmiMain terminated with EXIT_FAILURE
Process[17] 'HmiMain' should 'ignore all': not restarted"""


def window(*rows, log="", beats=(1, 2), times=(0, 5)):
    return {"bench_ok": True, "supervisor": log, "samples": [
        {"pidin": row, "heartbeat": beat, "guest_s": now}
        for row, beat, now in zip(rows, beats, times, strict=True)
    ]}


class HealthTest(unittest.TestCase):
    def test_loss_control(self):
        capture = {"bench_ok": True, "supervisor": EXIT,
                   "samples": [{"pidin": row} for row in (LIVE, HEADER, HEADER)]}
        self.assertEqual(classify(capture), ("dead", "supervisor_exit_and_absence"))
        for line in EXIT.splitlines()[:2]:
            log = line.replace("HmiMain", "/usr/Hmi/bin/HmiMain")
            self.assertEqual(classify(window(LIVE, HEADER, log=log))[0], "dead")

    def test_absence_or_conflicting_exit(self):
        for log in ("", EXIT.splitlines()[-1], EXIT.replace("HmiMain", "HmiMainHelper")):
            self.assertEqual(classify(window(LIVE, HEADER, log=log))[0], "unknown")
        self.assertEqual(classify(window(LIVE, LIVE, log=EXIT))[0], "unknown")

    def test_restart(self):
        for row in (LIVE.replace("204835", "99"), LIVE.replace("00:00", "00:02")):
            self.assertEqual(classify(window(LIVE, row, beats=(9, 0)))[0], "restarted")
        log = "Process[17] '/usr/Hmi/bin/HmiMain' restarted"
        self.assertEqual(classify(window(LIVE, LIVE, log=log))[0], "restarted")

    def test_guest_clock_reset(self):
        reboot = window(LIVE, LIVE.replace("204835", "99"), times=(100, 1))
        self.assertEqual(classify(reboot)[0], "unknown")

    def test_heartbeat_independent_of_cpu(self):
        self.assertEqual(classify(window(LIVE, LIVE))[0], "healthy")
        busy = LIVE.replace("6.119", "9.999")
        stalled = window(LIVE, busy, beats=(0, 0))
        self.assertEqual(classify(stalled)[0], "hung")
        self.assertEqual(classify(stalled, 5.01)[0], "unknown")
        for end, expected in ((7, "unknown"), (8, "hung")):
            capture = window(LIVE, LIVE, LIVE, beats=(1, 2, 2), times=(0, 3, end))
            self.assertEqual(classify(capture)[0], expected)

    def test_bad_evidence(self):
        for row in ("", HEADER + "permission denied", LIVE + LIVE, None, "204835 HmiMain"):
            self.assertEqual(classify(window(LIVE, row, log=EXIT))[0], "unknown")
        for beats in ((2, 1), (None, None), (True, True), (1, "2")):
            self.assertEqual(classify(window(LIVE, LIVE, beats=beats))[0], "unknown")
        for now in (0, -1, None, float("nan"), float("inf")):
            self.assertEqual(classify(window(LIVE, LIVE, times=(0, now)))[0], "unknown")

    def test_bench_precedence(self):
        capture = window(LIVE, HEADER, log=EXIT)
        capture["bench_ok"] = False
        self.assertEqual(classify(capture)[0], "bench_failure")
        del capture["bench_ok"]
        self.assertEqual(classify(capture)[0], "unknown")

    def test_cli(self):
        for payload, code, state in [
            (json.dumps(window(LIVE, LIVE, log="PRIVATE")), 0, "healthy"),
            (json.dumps(window(LIVE, HEADER, log=EXIT)), 1, "dead"),
            ("PRIVATE", 2, "unknown"),
            ('{"bench_ok":false}', 2, "bench_failure"),
        ]:
            result = subprocess.run([sys.executable, "-I", "-B", str(CLI)],
                                    input=payload, text=True, capture_output=True, timeout=10)
            self.assertEqual(result.returncode, code)
            self.assertEqual(json.loads(result.stdout)["state"], state)
            self.assertNotIn("PRIVATE", result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
