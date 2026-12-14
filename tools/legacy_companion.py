"""Build only the legacy half of the Play container from pinned history."""
from pathlib import Path
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BASE = "151c36f95bb540ab8ed8fc2fb4be888cf765bcf5"
SDK = "7a5a29f4e36cd954ffed902311e047b93064ec7a"
OUT = ROOT / "apps/composer/build/legacy"


def export(repo, commit, dest):
    with tempfile.TemporaryFile() as archive:
        subprocess.run(["git", "archive", commit], cwd=repo, stdout=archive, check=True)
        archive.seek(0)
        dest.mkdir(exist_ok=True)
        subprocess.run(["tar", "-xf", "-"], cwd=dest, stdin=archive, check=True)


def main():
    OUT.parent.mkdir(parents=True, exist_ok=True)
    env = {k: os.environ[k] for k in ("PATH", "HOME", "CROSS", "TMPDIR") if k in os.environ}
    with tempfile.TemporaryDirectory(dir=OUT.parent) as tmp:
        tree = Path(tmp)
        export(ROOT, BASE, tree)
        export(ROOT / "sdk", SDK, tree / "sdk")
        build = Path("apps/composer/build")
        subprocess.run(["make", "-j4", "-C", "apps/composer", "IMAGE_NAME=moth", "image"],
                       cwd=tree, env=env, check=True)
        (OUT / build).mkdir(parents=True, exist_ok=True)
        for name in ("composer.elf", "moth_p0_0xb1000.bin"):
            (tree / build / name).replace(OUT / build / name)


if __name__ == "__main__":
    main()
