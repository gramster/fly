# Moth for Play RT and Play+

The Lean baseline worked on both physical devices. This is experimental
community firmware. Keep a backup of your SD card and a working recovery
image. Confirm the hardware revision before installing. Use the separate
K66 release process for a first-generation K66 Play.

## Using the release kit

Extract moth-imx.zip. Check the files with `shasum -a 256 -c SHA256SUMS`
on macOS or `sha256sum -c SHA256SUMS` on Linux. REVISION lists the Moth
commit, SDK commit and compiler. Only a matching **.ppf** goes in the SD
card's Firmware folder. Keep other versions outside Firmware. Never flash
the raw .elf or .bin files.

If your PPF is absent, run the corresponding command from the extracted
folder with Python 3.10 or later. Supply the original unmodified PPF from
your own stock download, extracted from its archive.

| Device | Command | Output |
| --- | --- | --- |
| Original Play, i.MX RT | `python3 package_imx.py rt /path/to/PolyendPlay_v1.6.0.ppf` | PolyendPlay_MothRT.ppf |
| Play+ | `python3 package_imx.py plus /path/to/PlayPlus_v1.3.0.ppf` | PlayPlus_Moth.ppf |

The tool checks the stock SHA-256, ELF vectors and flash limits. The RT
package preserves the stock K66 companion and adapts the first 1 KiB of
the RT boot layout to enter Moth at the relocated application. The Plus
package uses the stock single-stream record layout. Use the device's
bootloader update procedure. Moth's in-app writer supports K66 only.

## Building and publishing

Use a clean recursive checkout with Arm GNU Toolchain 15.3.Rel2 on PATH.
Run `sh tools/build_imx_kit.sh` at the repository root. The kit goes in
`build/moth-imx`. Move any prior kit aside first. The workflow adds
SHA256SUMS and creates the zip. GitHub Actions builds on main pushes,
manual dispatch and tags matching `imx-v*`. Only these tags create a draft
GitHub release. Review the kit and test both devices before publication.

By default the kit contains both applications and the packaging tools.
Optional Actions repository variables `MOTH_RT_STOCK_URL` and
`MOTH_PLUS_STOCK_URL` enable automatic PPF generation independently.
Use direct public HTTPS links to the exact PPFs above only where permitted
to distribute the resulting image. A wrong digest fails the job.
No stock downloads are committed to this repository.

## Lean baseline

The interrupt-driven keypad path retains a recovery poll. RT uses
instruction cache, both devices keep the wave tables in OCRAM, and the
render loops use ITCM. FM skips work for steady envelopes and zero
feedback. Sample playback skips unity-rate interpolation at whole samples.
The trial stall reboot was removed. The existing audio watchdog can still
recover a stalled stream. A clean build with
`P2_DEFINES=-DCOMPOSER_PERF_DIAG=1` enables timing diagnostics.

The following SHA-256 values identify the two hardware-tested PPFs.
Later commits and toolchains may produce different hashes.

- RT `933cd78a91787cc4a911fa57e1e66f605b650f3e95158ccb2b9b8ffd71b85327`
- Plus `19669eae10b0480b59a7878c90f78f8b3540c4f652130b6a0b4605ac00c86791`

For regression testing, play Moog House for 30 seconds, stop and verify
silence, pad input and the moving playhead on restart. Repeat with FM
feedback and a restored sample. Run `tools/check_m7_render.py` with
`--qemu` pointing at PlayEmu to compare kernel output and state hashes
and guest instruction counts. Hardware timing needs a physical test.
