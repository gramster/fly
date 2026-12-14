"""Convert Moth v1 banks to individual files. Source banks stay untouched."""
import argparse
from pathlib import Path
import re
import struct
import zlib


def split(source, card, include_factory=False):
    total = 0
    for engine, folder in enumerate(('WT', 'FM', 'DRUMS')):
        path = source / f'PRESET_{folder[0]}.BNK'
        if not path.exists():
            continue
        bank = path.read_bytes()
        if (len(bank) != 16 + 128 * 640 or
                struct.unpack_from('<4sHHHH', bank) != (b'MBNK', 1, engine, 128, 640)):
            raise ValueError(f'Invalid Moth bank {path}')
        for i in range(0 if include_factory else 64, 128):
            start = 16 + i * 640
            record = bank[start:start + 640]
            if not record[0]:
                continue
            if record[1] != engine or struct.unpack_from('<H', record, 4)[0] > 37:
                raise ValueError(f'Invalid record {i} in {path}')
            root = card / 'Moth' / 'Presets' / folder
            if i < 64:
                name = record[8:24].split(b'\0')[0].decode('ascii', 'replace')
                name = re.sub(r'[^a-zA-Z0-9 _-]', '_', name).strip()
                out = root / 'Factory' / f'{i+1:02} {name}.MPR'
            else:
                out = root / 'User' / f'U{i-63:02}.MPR'
            data = struct.pack('<4sI', b'MPR1', zlib.crc32(record)) + record
            out.parent.mkdir(parents=True, exist_ok=True)
            if not out.exists() or out.read_bytes() != data:
                with out.open('xb') as f:
                    f.write(data)
            total += 1
    return total


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('source', type=Path, help='directory containing PRESET_*.BNK')
    cli.add_argument('card', type=Path, help='SD card root or staging directory')
    cli.add_argument('--factory', action='store_true', help='also export factory slots')
    args = cli.parse_args()
    print(f'{split(args.source, args.card, args.factory)} individual presets')
