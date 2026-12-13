#!/bin/sh
# Run from the Moth root in a clean recursive checkout.
set -eu
out=build/moth-imx
mkdir -p build
mkdir "$out"
make -j4 -C apps/composer m7-link-rt-stock-boot m7-link-plus
for board in rt plus; do
    target=$board
    if [ "$board" = rt ]; then target=rt_stock_boot; fi
    cp "apps/composer/build/lp_m7_$target/composer.elf" "$out/$board.elf"
    "${CROSS:-arm-none-eabi-}objcopy" -O binary "$out/$board.elf" "$out/$board.bin"
done
mkdir -p "$out/sdk/tools" "$out/sdk/libplay/boards/imx" "$out/licenses"
cp sdk/tools/make_m7_image.py sdk/tools/ppf.py "$out/sdk/tools/"
cp sdk/libplay/boards/imx/app_sources.mk "$out/sdk/libplay/boards/imx/"
cp sdk/LICENSE sdk/THIRD_PARTY.md "$out/sdk/"
cp licenses/OFL.txt ui/puff.h "$out/licenses/"
head -19 sdk/libplay/vendor/fatfs/ff.c > "$out/licenses/FatFs.txt"
cp LICENSE THIRD_PARTY.md tools/package_imx.py "$out/"
cp docs/IMX_RELEASE.md "$out/README.md"
git rev-parse HEAD > "$out/REVISION"
git -C sdk rev-parse HEAD >> "$out/REVISION"
"${CROSS:-arm-none-eabi-}gcc" --version >> "$out/REVISION"
