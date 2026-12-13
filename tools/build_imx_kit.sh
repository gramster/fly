#!/bin/sh
# Run from the Moth root in a clean recursive checkout.
set -eu
out=build/moth-firmware
mkdir -p build
mkdir "$out"
make -j4 -C apps/composer IMAGE_NAME=moth m7-package-rt m7-package-plus
app=apps/composer/build
cp "$app/lp_m7_rt_bundle/PolyendPlay_Moth.ppf" "$app/lp_m7_plus/PlayPlus_Moth.ppf" "$out/"
python3 tools/check_moth_bundle.py "$app" "$out"
mkdir -p "$out/sdk" "$out/licenses"
cp sdk/LICENSE sdk/THIRD_PARTY.md "$out/sdk/"
cp licenses/OFL.txt ui/puff.h "$out/licenses/"
head -19 sdk/libplay/vendor/fatfs/ff.c > "$out/licenses/FatFs.txt"
cp LICENSE THIRD_PARTY.md "$out/"
cp docs/IMX_RELEASE.md "$out/README.md"
git rev-parse HEAD > "$out/REVISION"
git -C sdk rev-parse HEAD >> "$out/REVISION"
"${CROSS:-arm-none-eabi-}gcc" --version >> "$out/REVISION"
(cd "$out" && python3 - <<'PY'
from hashlib import sha256
from pathlib import Path
with open("SHA256SUMS", "w", newline="\n") as sums:
    for path in sorted(Path(".").rglob("*")):
        if path.is_file() and path.name != "SHA256SUMS":
            print(sha256(path.read_bytes()).hexdigest(), path.as_posix(), sep="  ", file=sums)
PY
)
