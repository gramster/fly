#!/bin/sh
# Run from the Fly root in a clean recursive checkout.
set -eu
out=build/fly-firmware
mkdir -p build
mkdir "$out"
make -j4 -C apps/composer m7-package-rt m7-package-plus
make abi-test
app=apps/composer/build
cp "$app/lp_m7_rt_bundle/PolyendPlay_Fly.ppf" "$app/lp_m7_plus/PlayPlus_Fly.ppf" "$out/"
mkdir -p "$out/Play" "$out/PlayPlus"
cp -R "$app/lp_m7_rt_bundle/Moth" "$out/Play/"
cp -R "$app/lp_m7_plus/Moth" "$out/PlayPlus/"
for board in Play PlayPlus; do
    python3 tools/split_presets.py --factory presets/banks "$out/$board"
    test "$(find "$out/$board/Moth/Presets" -name '*.MPR' | wc -l)" -eq 192
    for synth in WT FM DRUMS ACD FAT DIRT VAP WTFM PERC CHIP SINE PHZ; do
        mkdir -p "$out/$board/Moth/Presets/$synth/User"
    done
done
cp tools/split_presets.py "$out/"
python3 tools/check_fly_bundle.py "$app" "$out"
mkdir -p "$out/sdk" "$out/licenses"
cp sdk/LICENSE sdk/THIRD_PARTY.md "$out/sdk/"
cp licenses/TrackerCE.txt licenses/OFL.txt ui/puff.h "$out/licenses/"
head -19 sdk/libplay/vendor/fatfs/ff.c > "$out/licenses/FatFs.txt"
cp LICENSE THIRD_PARTY.md "$out/"
cp docs/IMX_RELEASE.md "$out/README.md"
git rev-parse HEAD > "$out/REVISION"
if [ -n "$(git status --porcelain --untracked-files=normal)" ]; then
    echo "Local working tree changes included" >> "$out/REVISION"
fi
git -C sdk rev-parse HEAD >> "$out/REVISION"
python3 -B -c 'from tools.legacy_companion import BASE, SDK; print("Moth companion", BASE, SDK)' >> "$out/REVISION"
grep '^#define FLY_VERSION ' apps/composer/core/version.h >> "$out/REVISION"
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
