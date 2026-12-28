"""Synthetic fixtures only. Run with python -I -B tests/test_audio_qa.py."""
import json
from pathlib import Path
import random
import struct
import subprocess
import sys
import tempfile
import unittest
import wave

TOOLS = Path(__file__).resolve().parents[1] / "tools"
sys.path.insert(0, str(TOOLS))
import audio_qa as qa


class AudioQA(unittest.TestCase):
    def setUp(self):
        self.ref = qa.synthetic()[0][1][:1024]

    def cli(self, *args):
        return subprocess.run([sys.executable, "-I", "-B", str(TOOLS / "audio_qa.py"),
                               *args], capture_output=True, text=True)

    def test_synthetic(self):
        result = self.cli("--synthetic")
        self.assertEqual(result.returncode, 0, result.stderr)
        report = json.loads(result.stdout)
        self.assertEqual(report["source"], "synthetic")
        self.assertEqual(report["phone_negotiation"], "unverified")
        self.assertEqual(report["sample_rate_hz"], 16000)
        self.assertEqual(report["latency_samples"], 320)
        self.assertEqual(report["latency_ms"], 20)
        self.assertAlmostEqual(report["gain"], 0.5, delta=0.005)
        self.assertAlmostEqual(report["gain_db"], -6.02, delta=0.05)
        self.assertEqual(report["echo_delay_ms"], 60)
        self.assertAlmostEqual(report["echo_db"], -12.04, delta=0.05)

    def test_raw_rails_and_privacy(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "private-name.pcm"
            samples = self.ref + [-32768, 32767, -32767, 32766]
            data = struct.pack("<%dh" % len(samples), *samples)
            path.write_bytes(data)
            result = self.cli("--raw-rate", "16000", path, path)
            self.assertEqual(result.returncode, 0, result.stderr)
            report = json.loads(result.stdout)
            self.assertEqual(report["clipped_samples"], 2)
            self.assertEqual(report["clipped_fraction"], 2 / len(samples))
            self.assertEqual(report["gain"], 1)
            self.assertIsNone(report["echo_db"])
            self.assertEqual(report["source"], "user_pcm")
            self.assertNotIn(path.name, result.stdout + result.stderr)
            self.assertTrue(all(not isinstance(v, (list, dict)) for v in report.values()))
            self.assertEqual(list(path.parent.iterdir()), [path])
            self.assertEqual(path.read_bytes(), data)
            path.write_bytes(data[:-1])
            self.assertEqual(self.cli("--raw-rate", "16000", path, path).returncode, 2)

    def test_wav_formats(self):
        with tempfile.TemporaryDirectory() as folder:
            def fixture(name, rate, channels=1, width=2):
                path = Path(folder) / name
                with wave.open(str(path), "wb") as stream:
                    stream.setparams((channels, width, rate, 0, "NONE", "NONE"))
                    stream.writeframes(struct.pack("<1024h", *self.ref))
                return path

            ref = fixture("ref.wav", 16000)
            self.assertEqual(qa.read_pcm(ref), (16000, self.ref))
            other = fixture("other.wav", 8000)
            result = self.cli(ref, other)
            self.assertEqual(result.returncode, 2)
            self.assertIn("sample rate mismatch", result.stderr)
            for path in (fixture("stereo.wav", 16000, channels=2),
                         fixture("byte.wav", 16000, width=1)):
                with self.assertRaises(ValueError):
                    qa.read_pcm(path)
            with self.assertRaises(ValueError):
                qa.read_pcm(ref, 16000)

    def test_unrelated_silent_or_periodic(self):
        rng = random.Random(90)
        tone = [1000, 0, -1000, 0] * 256
        for ref, capture, status in (
            (self.ref, [rng.randrange(-5000, 5000) for _ in self.ref], "no_match"),
            (self.ref, [0] * 1024, "no_match"),
            (tone, tone, "ambiguous"),
        ):
            report = qa.analyze((16000, ref), (16000, capture))
            self.assertEqual(report["status"], status)
            for key in ("latency_ms", "gain", "echo_db"):
                self.assertIsNone(report[key])

    def test_inverted_truncated_and_dc_offset(self):
        capture = [0] * 73 + [100 - x for x in self.ref[:-73]]
        report = qa.analyze((16000, self.ref), (16000, capture))
        self.assertEqual(report["latency_samples"], 73)
        self.assertEqual(report["gain"], -1)
        self.assertIsNone(report["echo_delay_ms"])

    def test_invalid_reference(self):
        for ref in ([], self.ref[:64], [0] * 1024):
            with self.assertRaises(ValueError):
                qa.analyze((16000, ref), (16000, self.ref))


if __name__ == "__main__":
    unittest.main()
