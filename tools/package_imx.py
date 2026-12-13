#!/usr/bin/env python3
"""Complete an extracted Moth i.MX kit using a matching stock PPF."""
import argparse
import hashlib
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / "sdk/tools"))
from make_m7_image import package

STOCK = {
    "rt": ("PolyendPlay_v1.6.0.ppf", "e32ce373f67de3cdec531756f2c627f53624b83e11f3f80d5a350ddfcf65a163"),
    "plus": ("PlayPlus_v1.3.0.ppf", "535a903dffea93b9e624c7d0f613823812f7f7b1df74c91e93e3e93e8de94876"),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("board", choices=STOCK)
    parser.add_argument("stock", type=Path)
    args = parser.parse_args()
    board = args.board
    name, expected = STOCK[board]
    stock = args.stock.read_bytes()
    if hashlib.sha256(stock).hexdigest() != expected:
        parser.error(f"expected an unmodified {name} (SHA-256 {expected})")
    binary = (ROOT / f"{board}.bin").read_bytes()
    elf = (ROOT / f"{board}.elf").read_bytes()
    if board == "rt":
        data = package(board, binary, elf, stock_play=stock, rt_stock_boot=True)
        dest = Path("PolyendPlay_MothRT.ppf")
    else:
        data = package(board, binary, elf, stock_plus=stock)
        dest = Path("PlayPlus_Moth.ppf")
    if dest.exists():
        parser.error(f"move {dest} aside before packaging")
    with dest.open("xb") as output:
        output.write(data)
    print(hashlib.sha256(data).hexdigest(), dest)


if __name__ == "__main__":
    main()
