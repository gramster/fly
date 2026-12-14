#!/usr/bin/env python3
"""Verify both release files against fresh exports of all four linked ELFs."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

from package_imx import application, check_streams, companion
from image_contract import WINDOW, APP_ID_OFFSET, app_id_crc


def export(elf, *options):
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "export.bin"
        subprocess.run([os.environ.get("CROSS", "arm-none-eabi-") + "objcopy",
                        "-O", "binary", *options, elf, path], check=True)
        return path.read_bytes()


def check_modules(elf, directory):
    with tempfile.TemporaryDirectory() as tmp:
        manifest = Path(tmp) / "crc"
        subprocess.run([os.environ.get("CROSS", "arm-none-eabi-") + "objcopy",
                        "--dump-section", f".module_crc={manifest}", elf,
                        Path(tmp) / "copy"], check=True)
        checks = struct.unpack("<II", manifest.read_bytes())
    for i, name in enumerate(("WT", "FM")):
        image = (directory / f"{name}.moth").read_bytes()
        if (zlib.crc32(image) != checks[i] or
                image != (directory / f"{name}.MOT").read_bytes()):
            raise ValueError(f"{name} engine differs from {elf}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("app", type=Path)
    parser.add_argument("release", type=Path)
    args = parser.parse_args()
    app = args.app
    k66 = bytearray(export(app / "legacy/apps/composer/build/composer.elf", "--gap-fill", "0xff").ljust(WINDOW, b"\xff"))
    if k66[APP_ID_OFFSET:APP_ID_OFFSET+4] != bytes(4):
        raise ValueError("missing empty K66 build ID")
    struct.pack_into("<I", k66, APP_ID_OFFSET, app_id_crc(k66))
    rt = app / "lp_m7_rt_bundle"
    entry = export(rt / "entry.elf", "-j", ".text")
    plus = app / "lp_m7_plus/composer.elf"
    play = rt / "composer.elf"
    check_streams(args.release / "PolyendPlay_Fly.ppf", [
        (0, companion(k66)),
        (0x60020000, application("rt", export(play), play.read_bytes(), entry))])
    check_streams(args.release / "PlayPlus_Fly.ppf", [
        (0x60030000, application("plus", export(plus), plus.read_bytes()))])
    check_modules(play, args.release / "Play/Moth/Engines")
    check_modules(plus, args.release / "PlayPlus/Moth/Engines")
    print("Verified both FM and WT module sets")
    print("Verified Play K66, RT entry, RT application and Play+ against frozen Moth and Fly ELFs")


if __name__ == "__main__":
    main()
