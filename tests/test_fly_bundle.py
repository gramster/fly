#!/usr/bin/env python3
"""Packaging invariants. Run after the three firmware builds."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from package_imx import application, check_streams, companion, stream
from ppf import rec

BUILD = ROOT / "apps/composer/build"


class BundleTests(unittest.TestCase):
    def test_companion_crc(self):
        data = bytearray((BUILD / "legacy/apps/composer/build/moth_p0_0xb1000.bin").read_bytes())
        companion(data)
        data[0x800] ^= 1
        with self.assertRaises(ValueError):
            companion(data)

    def test_board_and_entry(self):
        rt = BUILD / "lp_m7_rt_bundle"
        app = (rt / "composer.bin").read_bytes()
        elf = (rt / "composer.elf").read_bytes()
        entry = bytearray((rt / "entry.bin").read_bytes())
        with self.assertRaises(ValueError):
            application("plus", app, elf)
        for off in (0, 4, 0x32c):
            wrong = entry.copy()
            wrong[off] ^= 1
            with self.assertRaises(ValueError):
                application("rt", app, elf, wrong)

    def test_stream_boundaries(self):
        inputs = [(0, bytes(65552)), (0x60020000, bytes(range(32)))]
        first, second = [b"".join(stream(*item)) for item in inputs]
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "test.ppf"
            path.write_bytes(first + second)
            check_streams(path, inputs)
            for bad in (first, second + first, first + second + second,
                        first + second[:-len(rec(1, 0, b""))],
                        first.replace(rec(2, 0, b"\x10\x00"), b"") + second,
                        first + second.replace(b":10", b":11", 1)):
                path.write_bytes(bad)
                with self.assertRaises(ValueError):
                    check_streams(path, inputs)


if __name__ == "__main__":
    unittest.main()
