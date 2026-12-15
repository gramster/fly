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

*Shameless unrelated plug: check out my multi-track song generator, [Flux](https://infinitescribble.com/flux). I think it's really cool.*

![Fly playing an eight-lane STEP pattern on the full PlayEmu Play RT panel](docs/fly-panel.png)

[User manual](docs/MANUAL.md) · [Installation and recovery precautions](docs/IMX_RELEASE.md) · [Performance measurements](docs/PLAYBACK_PERFORMANCE.md)

## Before installing

Fly 0.1.0 is experimental. The default 600 MHz attempt exceeds the rating
of 528 MHz parts. The [optional 720 MHz overclock](#optional-720-mhz-overclock)
exceeds both 528 and 600 MHz ratings. Read the [clock notes](docs/IMX_RELEASE.md#cpu-clock-on-imx-boards)
and back up your entire card before installing. Use Fly at your own risk.
The authors accept no responsibility for hardware failures or other losses
incurred through the use of this software.

## Quick install

1. **Get the complete kit.** Open a successful [Fly firmware build](https://github.com/gramster/fly/actions/workflows/imx-firmware.yml), sign in to GitHub and download **fly-firmware.zip** under **Artifacts**. Extract it. Keep the firmware and SD files from the same build together.
2. **Prepare the microSD card.** An existing working Play card is fine. For a new card, use [MBR with one primary FAT32 or exFAT partition](https://backstage.polyend.com/t/what-capacity-sd-cards-can-be-used-with-polyend-play-and-whats-the-file-partition-format-used/221). Formatting erases the card. Save a copy of your [stock firmware](https://polyend.com/downloads/) on your computer for recovery.
3. **Copy the files for your model.** Put the indicated `.ppf` in `/Firmware/` and merge the indicated `Moth` folder into the card root. Keep the name `Moth` and preserve your own presets, projects and samples. **Leave exactly one .ppf in Firmware** because emergency flashing can select any .ppf in that folder.

| Hardware | Copy into `/Firmware/` | Copy to the card root as `/Moth/` |
|---|---|---|
| Gen 2 Play (i.MX RT) | `PolyendPlay_Fly.ppf` | `Play/Moth/` |
| Play+ | `PlayPlus_Fly.ppf` | `PlayPlus/Moth/` |

For example, a Gen 2 Play card should look like this after copying.

```text
/
├── Firmware/PolyendPlay_Fly.ppf
├── Moth/
│   ├── Engines/          FM.moth, FM.MOT, WT.moth, WT.MOT
│   ├── Presets/          192 factory presets plus your User folders
│   └── Synths/           optional .psyn files
├── Patches/              optional Play+ patches, organized by synth
└── SAMPLES/              optional WAV files
```

### Flash or restore

Safely eject the card, insert it with the instrument off and use stable USB power. Leave the card and power connected until the update finishes.

- **From stock firmware**, start normally. Open **Settings → Firmware → Update Firmware** (some [Play versions](https://polyend.com/manuals/play/) call it **Config → Firmware**). Select the matching `.ppf`, press the encoder and confirm. See also [Polyend’s Play+ instructions](https://polyend.com/downloads/play-plus-downloads/).
- **From Fly or Moth, or if the unit won’t boot**, use [emergency flashing](https://backstage.polyend.com/t/how-do-i-perform-the-emergency-flashing-procedure-with-polyend-play/284). With the unit off, disconnect and reconnect USB power. Hold the recessed reset button near USB with a paper clip, press Power and release reset once the unit turns on. Flashing starts automatically. To restore stock, repeat with only your model’s original Polyend `.ppf` in `/Firmware/`.

After reboot, check for **FLY** on the splash screen. If FM or WT is silent, check that `/Moth/Engines/` is directly at the card root and matches the installed update.

### Optional 720 MHz overclock

Fly’s SD card switch has been tested successfully on a **Gen 2 Play (i.MX RT)** and a Play+.
Stability under sustained load may vary between units. That said, stock Play+ firmware runs at this speed.

- **On a computer**, create an empty file named `/Moth/720MHZ.ON` on the card. Check that the filename has no extra `.txt` extension.
- **On the device**, stop playback, press **SAVE** and wait for **SAVED**. In **SYSTEM**, use A/B to highlight **FW UPD**. Hold Shift and push the encoder, then release Shift. Push again to toggle the file and reboot, or press **FILL** to cancel.
- **After startup**, check SYSTEM for **OC 720**, **CPU 720 MHz** and **CFG 720**. Fly attempts 720 MHz every time it boots with that file present.

**If the device is unstable or won’t boot**, power it off and delete `/Moth/720MHZ.ON` on a computer. The next boot uses the default clock settings. No reflash is needed.

### Add Polyend synths (optional)

1. Open [Polyend’s Tracker CE factory plugins](https://github.com/polyend/tracker-ce/tree/v1.1.0/synth/prebuilt) and review the included license. Click **Download raw file** for each synth you want — ACD, DIRT, FAT, PERC, PHZ, VAP or WTFM. These files run native code, so use trusted sources only.
2. Create `/Moth/Synths/` and copy the unmodified files directly into it, for example `/Moth/Synths/VAP.psyn`. Keep existing Play+ patches in `/Patches/VAP/` or the corresponding synth folder. For PHZ, copy the optional [Tracker CE phase distortion patches](https://github.com/polyend/tracker-ce/tree/v1.1.0/sd-card/System/Synths/Patches/PHZ) into `/Patches/PHZ/`.
3. Reboot, stop playback and tap **SOUND**. Press **Shift + PREV** for the engine list, choose **VAP** or another installed synth and push the encoder. Choose **INIT** or a patch, push again and play the lower six pad rows.

See the [installation guide](docs/IMX_RELEASE.md) for verification, preset migration and plugin limits.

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
Run `python3 tools/manual_shots.py --panel` to refresh the README image.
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
