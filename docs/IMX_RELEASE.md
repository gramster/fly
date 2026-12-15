# Fly firmware for Play and Play+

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
| Original Play with i.MX RT | `PolyendPlay_Fly.ppf` | Frozen Moth K66 followed by Fly RT |
| Play+ | `PlayPlus_Fly.ppf` | Fly Play+ only |

**Download the complete `fly-firmware.zip` for i.MX.** FM and WT require
the matching SD files from the same build. Extract the archive and verify it
with `shasum -a 256 -c SHA256SUMS` on macOS or `sha256sum -c SHA256SUMS` on
Linux. REVISION records the source revisions and compiler.

## Install the engines

1. For an i.MX Play, merge `Play/Moth` into the card's root. For Play+,
   use `PlayPlus/Moth`. Preserve existing project and sample directories.
   The card should contain `/Moth/Engines/` directly. K66 uses its built-in
   engines and ignores these files.
2. Copy both FM and WT files and the Presets folder. Both FAT32 and exFAT
   support long names. Short `.MOT` and `.PSY` aliases still work. Keep the
   matching directory with each PPF when archiving or rolling back firmware.
3. Optional synths go in `/Moth/Synths/`. Use `ACD.psyn` on either card
   format. The other recognized names are FAT,
   DIRT, VAP, WTFM, PERC, CHIP, SINE and PHZ. Supply your own compatible v1 M7
   files up to 144 KiB. Six different plugins can be resident at once.
   The kit includes no Polyend factory plugins. OXIDE needs a sample-slot
   host and is unsupported.
4. Select an engine on SOUND. Missing files leave that engine silent.
   After replacing a file, reboot or deselect it on all tracks before
   selecting it again. Back up projects before using an older build that
   does not recognize the new engine IDs.

**Only use trusted plugins.** A synth executes native code with firmware
privileges. A corrupt or incompatible plugin can crash the device. The
native FM/WT checksums catch mismatched files but do not authenticate them.

## Editing modulation during playback

Open MOD and tap an empty matrix cell to create a route at +35%. Hold
the cell and turn the main encoder to change depth by one percentage
point per detent, from −100% to +100%. The header reads TURN FOR DEPTH
during the hold. For 20-point steps, press Shift **after** holding the
cell. Shift first and then tap removes the route. Release the cell to
scroll destinations again. NEXT opens KNOBS for curve, polarity and mute.

Live mute, scale, step and modulation edits keep the sequencer running.
Scale and timing edits take effect at the next block the sequencer prepares.
Notes already playing on other tracks can sustain through a mute.

In STEP, press a trigger to see its values and turn K6 while holding it
to change its ratchet count. Release to restore the brush or previous
selection. Shift-tap several existing triggers to edit them together.
Press the main encoder to clear the selection. An empty pad takes the
displayed values. See [manual section 7.4](https://github.com/gramster/fly/blob/main/docs/MANUAL.md#74-editing-one-or-more-steps-step-lock)
for relative edits, choice controls and hands-free locking.

On ACD, FAT, DIRT, VAP, WTFM and PHZ, STEP velocity scales the individual
voice output as well as passing through to the plugin. PERC applies its
own velocity response. Repeated hits share the instrument's voice pool
across tracks. At capacity Fly fades a released voice first, then the
oldest eligible held voice if necessary. PERC has one plugin handle.

On the SOUND start page, hold Shift and turn the main encoder to set
the current track to 1, 2, 4 or 8 voices. The project saves the limit.
Older MONO and POLY settings map to 1 and 8 respectively. A track cap
does not reserve voices. Tracks using the same plugin share its pool.
The engine also enforces a global 20-voice ceiling and a CPU budget
that accounts for effects. A ratchet gates its lane between hits with
a short fade and reclaims that voice on a fast retrigger. The final
hit keeps its normal release.

On i.MX, System Info shows V (active voices / engine ceiling), STEAL
(replacements scheduled), REJ (failed audio admissions) and CUT (CPU
guard cut events, not the number of voices removed). Select a plugin
track to see track usage / limit, shared POOL capacity and CYC/FRAME.
The latter is a smoothed measurement of one voice's render and post-
process calls. It retains the last reading when idle. See
[playback measurements](https://github.com/gramster/fly/blob/main/docs/PLAYBACK_PERFORMANCE.md) for the benchmark.

## Presets and sound pages

Each synth has its own directory in `/Moth/Presets/`. WT, FM and DRUMS
each come with 64 individual `.MPR` files under `Factory/`. Keep the
number prefixes for factory order. No banks are required on i.MX.

Fly reads the stock Play+ `/Patches/<synth>/` folders directly.
For example, `/Patches/VAP/Bass/Deep.patch` uses `/Moth/Synths/VAP.psyn`.
You can also keep patches under `/Moth/Presets/VAP/`. Both trees appear
in the same browser. Saves always go under `/Moth/` and leave stock files intact.
Select VAP on SOUND, turn the encoder on PRESETS, then push to load.
INIT starts from plugin defaults. Use the page buttons to step through
PARAMS 1, PARAMS 2 and so on. The first page reserves a knob for VOICES.
Fly exposes all 84 PERC parameters over seven pages, all 63 WTFM,
60 VAP parameters and 62 PHZ parameters over five pages each. Available pages follow plugin metadata.

The browser lists up to 512 imported files per synth in path order,
including up to four nested directories. Paths must fit in 159 UTF-8
bytes. The display shows up to 31 bytes of the relative name. Reboot
after changing files externally. Patches up to 16 KiB import synth
parameter values. Fly ignores Polyend macro assignments and sequences
and rejects patches with sample dependencies. Use the correct folder
since some Polyend product families reuse numeric instrument IDs.

SAVE on PRESETS writes a Fly snapshot including the synth, filter,
modulation and insert settings. Imported sounds stay untouched. The
first save from INIT or an imported sound takes a free user slot. Saving
on a user slot replaces it. User files live in `User/U01.MPR` through
`User/U64.MPR` with editable names stored inside. Keep this naming
pattern for editable slots. Other files are read-only in the browser.
Projects store the selected values and edits, so moving the source
preset does not break recall. The synth module is still required.

To migrate existing WT, FM and drum user slots, back up the card and run
`python3 split_presets.py /path/to/old/card /path/to/new/card` from the
unpacked kit. This leaves the original banks intact and refuses to replace
different files. K66 keeps its existing bank format and built-in engines.

## MIDI Out tracks

On i.MX select MIDI OUT on SOUND while stopped, then open its routing
page. Choose channel 1–16 and USB, DIN or BOTH. Defaults are channel 1
and BOTH. The project remembers each route. Sequenced notes, live keys
and MIDI CC automation use it without allocating audio voices or loading
a plugin. Changing destination releases held notes at the old destination.
Other tracks keep their existing MIDI mirror settings.

## What loads

Selected tracks share one code image per engine. Their parameter values
remain independent. A cued project preloads before the switch. Old voices
retain their code through the end of their fade. A cue fails if its synths
cannot fit alongside the current set. Empty tracks saved by this branch
do not request WT. Older saves treat default WT tracks as selected because
they lack selection flags.

FM and WT keep the existing SOUND pages, envelopes and project IDs. Their
voice code runs from fixed ITCM addresses and the WT bank lives in OCRAM.
Only the SD read buffer uses external SDRAM for those two modules. The
fixed regions stay reserved even after deselection. Drums and Sample stay
built in. Drums uses flash for its synthesis code and has no comparable
large table bank to reclaim. The sample pool remains 12 MiB.

The external plugin pool reserves six 256 KiB SDRAM slots. A synth uses
one slot and up to eight voices shared among tracks. The first 37 controls
use the engine parameter table and support automation. Up to 64 more
are editable on SOUND and stored at signed 16-bit precision in the
project extension. These extra controls have no automation or step locks.
MOD offers up to 37 direct synth targets independently of SOUND page
order and automation. ACD (24), FAT (20), DIRT (26), VAP (35), WTFM (34),
CHIP (22), SINE (4) and PHZ (35) expose all named continuous controls. PERC has 37
curated targets covering all six drum voices, their levels, waveshaping
and three EQ bands. The list is built into the adapter in psyn.c.
Saved pins keep their existing IDs for controls 0–36. Higher controls
use destination IDs starting at 78, after MIX and FX. Older pins for
excluded switches or blank controls stay dormant. The track still has
16 simultaneous routes. Polyend macro assignments are not imported.

Fly maps the controls
from -1 to +1 around the factory default. The adapter buffers 128 frames
at 44.1 kHz and folds stereo to mono before the Fly mixer. Tracker macro
layouts, sample slots, external file access and auxiliary sends are
unsupported. Plugins must fit the 128 KiB file buffer, allocate only
during setup, and fit their loaded image and allocations in one slot.
IDs 5–12 identify the eight synths. ID 13 is reserved for MIDI OUT.
Keep these IDs stable in future projects.

## Update the device

Keep the two original Play streams together. Use the device's bootloader
update procedure. Use only the update for your model.

The original Play bootloader container includes a K66 stream built from
Moth 0.5.5 at `151c36f95bb540ab8ed8fc2fb4be888cf765bcf5`. A K66 Play
would receive Moth, with none of the new Fly features. Keep using Moth
on that hardware. The Play+ package has a single Fly stream.

## Build and verify

Use full Git history for Fly and its SDK. The companion build exports both pinned commits with git archive. Source ZIPs and shallow clones may lack these commits.

Start with a clean recursive checkout, Make, Python 3.10+ and Arm GNU
Toolchain 15.3.Rel2 on PATH. From the repository root run

```sh
git submodule update --init --recursive
sh tools/build_imx_kit.sh
python3 tests/test_fly_bundle.py
```

To exercise the linked M7 engines without hardware, install
`unicorn==2.1.4` and `pyelftools==0.32` in a Python environment and run
`python3 tests/test_arm_modules.py`. Optionally set `PSYN_DIR` to a local
directory containing the seven v1.1.0 factory files and `PSYN_SDK_DIR` to the
directory containing CHIP.psyn and SINE.psyn for the extended checks.
With `PSYN_DIR` set, the test edits STEP while stopped and during playback,
checks rendered energy at two velocities and counts ratchets at each
plugin's MIDI entry point. It also verifies eight PCM attacks, seven
quiet gaps and a final release. The mono lane tests in test_lane_audio
exercise same-block retriggers and stale note-offs without plugin files. Run `make build/test_shared_voices` and
`./build/test_shared_voices` to test cross-track slot reuse without plugins.
With those files available, set `PATCH_ZIP` to a local ZIP with
`ACD/*.patch`, `FAT/*.patch`, `PHZ/*.patch`, `VAP/*.patch` and `WTFM/*.patch` to
exercise preset import. No plugin or Polyend patch is bundled.
Set `MOTH_COUNT_INSTRUCTIONS=1` to count ARM instructions in the
render and mixer for 512 steady frames with 1, 4 and 8 voices where supported, preset navigation,
lane scans and modulation. Use the same plugin files for comparisons.
Compare the stereo PCM hash with the same options and patch set. The
test mocks the filesystem and engine selection. Instruction counts
exclude SD latency and do not predict real-time CPU load.

For live input checks, add `--live-input --acid303` to the
`tools/check_m7_integration.py` invocation for the packaged test card.
The test project needs a free first-track route and an empty top-left
matrix cell. The test exercises both pad buses, track selection, mute,
the held matrix encoder gesture and all 15 panel knob wake counters.
It checks audio deadlines, late sequencer events, USB clock and audio
output. Confirm physical response and sustained load on the device.

The output directory is `build/fly-firmware`. Move a previous output
directory aside before rebuilding. For individual updates, use
`make -C apps/composer m7-package-rt` or
`make -C apps/composer m7-package-plus`.

The original Play package has two independently terminated Intel HEX
streams. The first is the padded 0xB1000-byte K66 application with its
Moth build CRC. The second starts at 0x60020000. Fly's 1 KiB entry block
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

GitHub Actions builds on main pushes, manual dispatch and `v*` tags.
Tags create draft releases for review. Only the two verified Fly packages, matching engine files,
checksums, revision information, documentation and notices go into the
archive. Firmware files stay out of Git.

## CPU clock on i.MX boards

**Optional 720 MHz overclock** on Play RT and Play+ only. This exceeds
[NXP’s RT1050 ratings](https://www.nxp.com/products/i.MX-RT1050).
The SD card switch successfully started Fly at 720 MHz on a physical
Gen 2 Play (i.MX RT). On Play+, the Fly switch has been tested in
emulation. Sustained playback at 720 MHz still needs testing on both
models. Instability can cause data loss.

Fly checks for `/Moth/720MHZ.ON` once at startup, after mounting the card
and before loading the project or starting audio. An empty file enables
the 720 MHz attempt on every boot with that card. **If unstable, power off
and remove the file on a computer.** Booting without the card also skips
the attempt. Rebooting with the file still present will try again.

To toggle the file on the device, save the project and stop playback.
Select **SYSTEM → FW UPD** with A/B. Hold Shift and push the encoder,
then release Shift. FILL cancels. Push again to change the file and
reboot. Resuming AUTOSAVE.LIV counts as unsaved until you press SAVE
and see SAVED. Use Shift + SAVE → SAVE AS to preserve a previous version.
A normal push on FW UPD opens the firmware picker.

Check SYSTEM for **OC 720**, **CPU 720 MHz** and **CFG 720**.
OFF means no marker. NO SD or SD ERROR means the card or marker could
not be checked. BASE, TIMER and TREE indicate that the initial clock,
32 kHz reference or clock tree failed a prerequisite. ALT, PLL, DIV,
MUX and SWITCH identify a failed transition. CAL means the timing
measurement did not confirm the rate. Record CPU, RAW and CFG if a
check fails, then remove the file.

Fly keeps its existing voltage target, switches the ARM PLL and divider
from internal RAM and recalibrates DWT and SysTick before audio starts.
IPG remains at CPU/4 (180 MHz at 720). The 528 MHz PLL is the fallback
on lock failure. PLL lock alone cannot establish stability under load.

**Clock risk.** On a processor marked MIMXRT1051CVL5B, 600 MHz exceeds the 528 MHz rating. This can cause instability, data loss or reduced lifetime. The fallback handles PLL lock failure only. Skip this build if you need rated operation.

Play RT and Play+ attempt 600 MHz when the inherited 528 MHz clock,
regulator, flash and SDRAM settings match the tested configuration.
The switch runs from internal RAM with the CPU temporarily on USB PLL /4.
It leaves the audio, flash and SDRAM clock sources alone. If the ARM PLL
fails to lock, the firmware attempts to use the 528 MHz system PLL.
The K66 startup is unchanged.

After a successful switch, timer calibration prefers the 32 kHz reference.
The automatic reference selection previously caused a calibration failure
on Play+ at startup. With the marker absent, look in SYSTEM for `CPU 600 MHz`, `CFG 600` and
`32K`. CPU shows the rate used for timing and CFG shows the clock tree
setting. RAW is the independent timer estimate and can read lower.
A Play+ diagnostic build booted and played audio at this setting.
The Gen 2 Play reported 600 MHz before the SD card switch was enabled.

## Hardware checks

Confirm the updater lists the right file, completes the update and boots
after a full power cycle. Check SD resume, pads, transport and display.
Play Moog House for 30 seconds, stop and check for silence and responsive
controls. Repeat with FM feedback and a restored sample. Record the board
revision and PPF checksum with the result.
