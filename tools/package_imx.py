#!/usr/bin/env python3
"""Create Play (Moth K66 + RT) or Play+ (Moth RT1062) from build outputs."""
import argparse
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "sdk/tools"))
from image_contract import app_id_crc, stored_app_id, validate, WINDOW
from make_m7_image import BOARDS, vector_from_elf
from ppf import rec, hex_records

# Preserve the flash window lengths tested on hardware, with erased tails.
LENGTH = {"rt": 757860, "plus": 1444452}
ENTRY_SIZE = 0x400


def stream(origin, data):
    """The first Play stream uses segmented addresses and no start record."""
    for i in range(0, len(data), 16):
        addr = origin + i
        if addr and not (addr & 0xffff):
            if origin:
                yield rec(4, 0, (addr >> 16).to_bytes(2, "big"))
            else:
                yield rec(2, 0, (addr >> 4).to_bytes(2, "big"))
        yield rec(0, addr & 0xffff, data[i:i+16])
    if origin:
        yield rec(5, 0, data[4:8][::-1])
    yield rec(1, 0, b"")


def check_streams(path, expected):
    """Decode the serialized PPF and check each stream against its input."""
    index = base = offset = 0
    started = False
    for kind, addr, payload in hex_records(path):
        if index >= len(expected):
            raise ValueError("unexpected extra stream")
        origin, data = expected[index]
        if kind == 0:
            if (started or not payload or addr + len(payload) > 65536 or
                    base + addr != origin + offset or
                    payload != data[offset:offset+len(payload)]):
                raise ValueError("invalid PPF address or payload")
            offset += len(payload)
        elif kind == (4 if origin else 2) and not addr and len(payload) == 2:
            base = int.from_bytes(payload, "big") << (16 if origin else 4)
        elif kind == 5 and origin and not addr and not started and payload == data[4:8][::-1]:
            started = True
        elif kind == 1 and not addr and not payload:
            if offset != len(data) or started != bool(origin):
                raise ValueError("incomplete stream")
            index += 1
            base = offset = 0
            started = False
        else:
            raise ValueError("unexpected PPF record")
    if index != len(expected):
        raise ValueError("missing stream or EOF")


def application(board, app, elf, entry=b""):
    origin, limit = BOARDS[board]
    target = origin + (ENTRY_SIZE if board == "rt" else 0)
    address, vector = vector_from_elf(elf)
    if address != target or not app.startswith(vector):
        raise ValueError("ELF and application vectors disagree")
    sp, reset = struct.unpack_from("<II", app)
    if sp != 0x20040000 or not reset & 1 or not target <= reset - 1 < target + len(app):
        raise ValueError("invalid Moth stack or reset vector")
    if board == "rt":
        # Thumb B.W +0x3fc at offset 0x32c reaches Reset_Handler at 0x72c.
        if (len(entry) != ENTRY_SIZE or reset != origin + 0x72d or
                struct.unpack_from("<II", entry) != (0x20060000, origin + 0x32d) or
                entry[0x32c:0x330] != bytes.fromhex("00 f0 fe b9")):
            raise ValueError("invalid Moth RT entry block")
        for src, dest, size in struct.iter_unpack("<III", entry[0x2a0:0x2dc]):
            if size and not (target <= src < src + size <= target + len(app)):
                raise ValueError("RT copy table outside application")
    elif entry:
        raise ValueError("Play+ uses direct startup")
    if len(entry) + len(app) > LENGTH[board] or LENGTH[board] > limit:
        raise ValueError("application exceeds update window")
    return (entry + app).ljust(LENGTH[board], b"\xff")


def companion(data):
    if len(data) != WINDOW or not validate(data)["jump"] or stored_app_id(data) != app_id_crc(data):
        raise ValueError("invalid K66 image contract or build CRC")
    return data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", choices=("play", "plus"))
    parser.add_argument("directory", type=Path)
    parser.add_argument("--k66", type=Path)
    args = parser.parse_args()
    play = args.model == "play"
    if bool(args.k66) != play:
        parser.error("only the original Play requires a K66 Moth build")
    directory = args.directory
    board = "rt" if play else "plus"
    app = application(board, (directory / "composer.bin").read_bytes(),
                      (directory / "composer.elf").read_bytes(),
                      (directory / "entry.bin").read_bytes() if play else b"")
    images = [(0, companion(args.k66.read_bytes()))] if play else []
    images.append((BOARDS[board][0], app))
    dest = directory / ("PolyendPlay_Moth.ppf" if play else "PlayPlus_Moth.ppf")
    tmp = dest.with_suffix(".tmp")
    with tmp.open("wb") as file:
        for origin, data in images:
            file.writelines(stream(origin, data))
    check_streams(tmp, images)
    tmp.replace(dest)
    print(f"Verified {len(images)} Moth stream(s) in {dest}")


if __name__ == "__main__":
    main()
