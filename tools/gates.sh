#!/bin/sh
# Check the same Play RT and Play+ packages that ship, without flashing.
set -eu
cd "$(dirname "$0")/.."
if [ "$#" -ne 0 ]; then
    echo "Fly builds build/fly-firmware. Legacy K66 snapshot tags are unsupported." >&2
    exit 2
fi
sh tools/build_imx_kit.sh
python3 tests/test_fly_bundle.py
make check-budget
