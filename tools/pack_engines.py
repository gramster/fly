"""Split firmware-linked ARM render kernels from the resident i.MX ELF."""
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path


def pack(objcopy, source, target):
    out = target.parent / 'Moth' / 'Engines'
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        sections = ['.moth_wt', '.moth_fm', '.moth_bank']
        files = [Path(tmp) / name for name in sections]
        dump, flags = [], []
        for name, path in zip(sections, files):
            dump.extend(['--dump-section', f'{name}={path}'])
            flags.extend(['--set-section-flags', f'{name}=noload,readonly'])
        subprocess.run([objcopy, *dump, source, Path(tmp) / 'copy'], check=True)
        wt, fm, bank = (path.read_bytes() for path in files)
        checks = bytearray()
        for idx, (name, code, data) in enumerate([('WT', wt, bank), ('FM', fm, b'')]):
            if not code or (idx == 0 and not data):
                raise ValueError(f'empty module section for {name}')
            image = struct.pack('<4sIII', b'MTH1', idx, len(code), len(data)) + code + data
            checks.extend(struct.pack('<I', zlib.crc32(image)))
            for ext in ('moth', 'MOT'):
                (out / f'{name}.{ext}').write_bytes(image)
        manifest = Path(tmp) / 'crc'
        manifest.write_bytes(checks)
        subprocess.run([objcopy, *flags, '--update-section', f'.module_crc={manifest}',
                        source, target], check=True)


if __name__ == '__main__':
    pack(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
