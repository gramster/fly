# Fly

Fly is a 16-track instrument for the **i.MX RT Polyend Play and Play+**.
Write steps by hand or choose from 17 generators, play samples, shape
synth patches, and arrange clips into a song. Hold a trigger to edit it
or Shift-tap several triggers to change them together.

Fly is built on the legacy of [Moth](https://github.com/cliffordmanasseh/moth)
by Clifford Manasseh. Moth targeted the Gen 1 Polyend Play with K66 processor; Fly 
instead targets the i.MX-processor-based Gen 2 Play and Play+. These are 
more powerful boards. Rather than constraining to the least common denominator,
Fly was created to leverage this more powerful hardware, including support 
for Polyend's synth engines.

![Fly step controls and pads captured in PlayEmu](docs/manual/img/step_edited.png)

[User manual](docs/MANUAL.md) · [Installation and recovery precautions](docs/IMX_RELEASE.md) · [Performance measurements](docs/PLAYBACK_PERFORMANCE.md)

## Before installing

Fly 0.1.0 is experimental.
The firmware attempts 600 MHz, which exceeds the rating of 528 MHz parts 
(but is below the 720MHz used by Polyend on the Play+).
Read the [clock notes](docs/IMX_RELEASE.md#cpu-clock-on-imx-boards) and
back up your entire card before deciding whether to test it. Use at 
your own risk; the author(s)
accept no responsibility for hardware failures or other losses incurred
through the use of this software.

Use the complete `fly-firmware.zip` from a verified build. Keep the update
and its matching engine files together. The Play and Play+ have different
images. Merge the appropriate card directory into the SD root. Fly retains
`/Moth/Engines`, `/Moth/Presets` and `/Moth/Synths` for compatibility.
The kit includes FM, wavetable and 192 presets. Optional Polyend synth
binaries and patches must be supplied separately. Only install trusted
modules, which run with firmware privileges.

## Build

Use Git, Make, Python 3.10+ and Arm GNU Toolchain 15.3.Rel2 on PATH.
Clone with full history so the original Play companion can be reproduced.

```sh
git clone --recurse-submodules https://github.com/gramster/fly.git
cd fly
sh tools/build_imx_kit.sh
python3 tests/test_fly_bundle.py
```

The verified kit is in `build/fly-firmware/`. Move it aside before
rebuilding. On Linux run `make test -j4` for the host suite. The
[verification guide](docs/IMX_RELEASE.md#build-and-verify) covers ARM
module tests, emulated hardware, and individual firmware targets.

To update illustrations, build PlayEmu with QEMU and ppf-extract in
`../playemu`, then follow [Appendix D](docs/MANUAL.md#appendix-d-how-the-pictures-were-made).
Pushes to main build firmware. Version tags such as `v0.1.0` create
draft releases for review after the firmware workflow passes.

## Development

On Linux install the X11 and ALSA development headers, NumPy and Pillow.
Run `make help` for the test targets. Use `make sim` and launch
`apps/composer/build/sim/composer` to work on the UI. Run
`make fuzz-ui FUZZ_SEEDS=1-40 FUZZ_JOBS=8` for the sanitizer UI harness.
The simulator runs host code. Use PlayEmu to exercise the actual ARM
images and their SD modules. The manual illustrations come from this path.

## Project history and boundaries

Fly preserves the history of [Moth](https://github.com/cliffordmanasseh/moth)
by Clifford Manasseh and my earlier [fork](https://github.com/gramster/moth).
Fly has its own main branch, version numbers and releases. To inspect
upstream changes locally, add the original project as a remote with
`git remote add upstream https://github.com/cliffordmanasseh/moth.git`.

Fly targets Cortex-M7. It can use internal RAM for time-critical work,
external SDRAM for project modules and the i.MX audio path independently
of the K66 memory budget. Board support stays in the pinned
[moth-sdk](https://github.com/gramster/moth-sdk) submodule. Its K66
support remains available to other applications. Only the original Play
package needs the legacy K66 stream. [The companion builder](tools/legacy_companion.py)
rebuilds it from frozen Moth and SDK revisions. K66 owners should use Moth.

Fly is an independent community project. Polyend does not endorse or
support it. See the [MIT license](LICENSE) and [third-party notices](THIRD_PARTY.md).
Polyend Play and Polyend Play+ are trademarks of Polyend.
