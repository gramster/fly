# Moth firmware for Play and Play+

Both updates are built from source. No Polyend firmware, stock download
or local packaging step is required.

**Experimental.** The three extracted applications passed PlayEmu checks.
Physical acceptance of these new update files and a cold boot on each
revision still need confirmation. Earlier hardware tests used different
packaging. Back up your card and have a recovery method before testing.
Do not attempt an update if you cannot recover the device.

## Choose your update

| Hardware | File | Contents |
| --- | --- | --- |
| Original Play, K66 or i.MX RT | `PolyendPlay_Moth.ppf` | Moth K66 followed by Moth RT |
| Play+ | `PlayPlus_Moth.ppf` | Moth Play+ only |

Open a successful [Moth firmware run](https://github.com/gramster/moth/actions/workflows/imx-firmware.yml)
and download the matching PPF directly from **Artifacts**. Tagged draft
releases also include both individual PPFs.

For both files, licenses and checksums, download and extract
`moth-firmware.zip`. From the folder
containing SHA256SUMS, run `shasum -a 256 -c SHA256SUMS` on macOS or
`sha256sum -c SHA256SUMS` on Linux. REVISION identifies the Moth and SDK
commits and the compiler.

For an SD update, put only the matching PPF in the card's Firmware folder.
Keep the two original Play streams together. Use the device's bootloader
update procedure. The K66-only web flasher and Moth in-app writer are
separate paths. For a standalone K66 build, use `make -C apps/composer image`.

## Build and verify

Start with a clean recursive checkout, Make, Python 3.10+ and Arm GNU
Toolchain 15.3.Rel2 on PATH. From the repository root run

```sh
git submodule update --init --recursive
sh tools/build_imx_kit.sh
python3 tests/test_moth_bundle.py
```

The output directory is `build/moth-firmware`. Move a previous output
directory aside before rebuilding. For individual updates, use
`make -C apps/composer m7-package-rt` or
`make -C apps/composer m7-package-plus`.

The original Play package has two independently terminated Intel HEX
streams. The first is the padded 0xB1000-byte K66 application with its
Moth build CRC. The second starts at 0x60020000. Moth's 1 KiB entry block
comes from `rt_entry.S` and `rt_entry.ld`. It branches directly to the
application linked at 0x60020400. Play+ starts at 0x60030000. Both M7
streams use generated HEX records and erased padding. No part of a
previous update file is reused.

The kit builder reads both packages back and compares each stream with
fresh binary exports of the K66, RT entry, RT application and Play+ ELFs.
The tests cover damaged CRCs, wrong boards, incorrect entry vectors,
missing streams and bad checksums. To also boot the independently extracted
images, build PlayEmu QEMU and ppf-extract in a sibling playemu checkout
and run each integration target separately.

```sh
make -C apps/composer m7-package-integration-rt
make -C apps/composer m7-package-integration-plus
```

GitHub Actions builds on main pushes, manual dispatch and `imx-v*` tags.
Tags create draft releases for review. Only the two verified Moth packages,
checksums, revision information, documentation and notices go into the
archive. Firmware files stay out of Git.

## CPU clock on i.MX boards

Play RT and Play+ attempt 600 MHz when the inherited 528 MHz clock,
regulator, flash and SDRAM settings match the tested configuration.
The switch runs from internal RAM with the CPU temporarily on USB PLL /4.
It leaves the audio, flash and SDRAM clock sources alone. If the ARM PLL
fails to lock, the firmware attempts to use the 528 MHz system PLL.
The K66 startup is unchanged.

After a successful switch, timer calibration prefers the 32 kHz reference.
The automatic reference selection previously caused a calibration failure
on Play+ at startup. In System Info, look for `CPU 600 MHz`, `CFG 600` and
`32K`. CPU shows the rate used for timing and CFG shows the clock tree
setting. RAW is the independent timer estimate and can read lower.
A Play+ diagnostic build booted and played audio at this setting.
The original i.MX Play still needs a hardware check at 600 MHz.

## Hardware checks

Confirm the updater lists the right file, completes the update and boots
after a full power cycle. Check SD resume, pads, transport and display.
Play Moog House for 30 seconds, stop and check for silence and responsive
controls. Repeat with FM feedback and a restored sample. Record the board
revision and PPF checksum with the result.
