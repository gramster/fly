#!/usr/bin/env python3
"""Compare M7 FM and sample kernels to their generic paths in PlayEmu."""
import argparse
from pathlib import Path
import subprocess
import tempfile
import time

from check_m7_integration import reply, u32


ROOT = Path(__file__).resolve().parents[1]
CASES = {
    "fm": ("steady", "steady+feedback", "ramp", "ramp+feedback"),
    "sample": ("unity", "unity-odd", "fractional", "pitched"),
}


def measure(args, folder, engine, reference):
    board = args.sdk / "libplay/boards/imx"
    elf = folder / "probe.elf"
    image = folder / "probe.bin"
    subprocess.run([
        args.prefix + "gcc", "-O3", "-fno-tree-loop-distribute-patterns",
        "-ffp-contract=off", "-fsingle-precision-constant", "-fno-math-errno",
        "-mcpu=cortex-m7", "-mthumb", "-mfpu=fpv5-sp-d16", "-mfloat-abi=hard",
        "-ffunction-sections", "-fdata-sections", "-DPLAY=1", "-DLIBPLAY_BOARD_RT",
        "-DBENCH_NO_RAMFUNC", "-I", ROOT, "-I", ROOT / "engine", "-nostartfiles",
        *([f"-D{engine.upper()}_M7_REFERENCE"] if reference else []),
        "-Wl,--gc-sections,--defsym=APP_ORIGIN=0x60020000", "-T", board / "probe.ld",
        board / "startup.S", ROOT / f"tools/bench_{engine}_m7.c",
        ROOT / "engine/sine_table.c", "-o", elf,
    ], check=True)
    subprocess.run([args.prefix + "objcopy", "-O", "binary", elf, image], check=True)
    with subprocess.Popen([
        args.qemu, "-M", "play-rt,audiodev=play", "-audiodev", "none,id=play",
        "-display", "none", "-monitor", "none", "-serial", "null",
        "-icount", "shift=1,sleep=off", "-qmp", "stdio", "-kernel", image,
    ], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True) as proc:
        try:
            proc.stdout.readline()
            reply(proc, {"execute": "qmp_capabilities"})
            deadline = time.monotonic() + 10
            while u32(proc, 0x20000020) != 0x12345678:
                if time.monotonic() > deadline:
                    raise RuntimeError(f"{engine} probe timed out")
                time.sleep(.05)
            return [u32(proc, 0x20000000 + 4*i) for i in range(8)]
        finally:
            proc.terminate()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--qemu", required=True)
    parser.add_argument("--prefix", default="arm-none-eabi-")
    parser.add_argument("--sdk", type=Path, default=ROOT.parent / "moth-sdk")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        for engine, cases in CASES.items():
            old, new = (measure(args, Path(folder), engine, ref) for ref in (True, False))
            for i, case in enumerate(cases):
                if old[i+4] != new[i+4]:
                    raise RuntimeError(f"{engine} {case} output/state hash changed")
                print(f"{engine} {case}  {old[i]} -> {new[i]} icount ticks "
                      f"({new[i]/old[i]-1:+.2%})  hash {new[i+4]:08x}")


if __name__ == "__main__":
    main()
