#!/usr/bin/env python3
"""Verify both release files against fresh exports of all four linked ELFs."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from package_imx import application, check_streams, companion
from image_contract import WINDOW, APP_ID_OFFSET, app_id_crc


def export(elf, *options):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "export.bin"
        subprocess.run([os.environ.get("CROSS", "arm-none-eabi-") + "objcopy",
                        "-O", "binary", *options, elf, path], check=True)
        return path.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("release", type=Path)
    args = parser.parse_args()
    app = args.app
    k66 = bytearray(export(app / "composer.elf", "--gap-fill", "0xff").ljust(WINDOW, b"\xff"))
    if k66[APP_ID_OFFSET:APP_ID_OFFSET+4] != bytes(4):
        raise ValueError("missing empty K66 build ID")
    struct.pack_into("<I", k66, APP_ID_OFFSET, app_id_crc(k66))
    rt = app / "lp_m7_rt_bundle"
    entry = export(rt / "entry.elf", "-j", ".text")
    plus = app / "lp_m7_plus/composer.elf"
    play = rt / "composer.elf"
    check_streams(args.release / "PolyendPlay_Moth.ppf", [
        (0, companion(k66)),
        (0x60020000, application("rt", export(play), play.read_bytes(), entry))])
    check_streams(args.release / "PlayPlus_Moth.ppf", [
        (0x60030000, application("plus", export(plus), plus.read_bytes()))])
    print("Verified Play K66, RT entry, RT application and Play+ against linked Moth ELFs")


if __name__ == "__main__":
    main()
