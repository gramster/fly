# Moth playback performance on the original Play

## ARM measurements

These counts come from the RT build in Unicorn with MOTH_COUNT_INSTRUCTIONS=1
and tests/test_arm_modules.py. The baseline is the earlier plugin build.
For benchmarks added during this pass, the baseline is the version just
before the corresponding preset or lane change. The 512-file preset case
starts with a populated index. The lane benchmark uses empty lanes.
The counts measure instructions within each operation. They exclude SD
latency, cache stalls and interrupt load, so the percentages cannot be
added or converted directly into available voices.

| Operation | Before | After | Reduction |
|---|---:|---:|---:|
| WT | 70,582 | 68,523 | 2.9% |
| FM | 57,986 | 55,927 | 3.6% |
| ACD 512 frames | 158,217 | 150,883 | 4.6% |
| FAT 512 frames | 183,606 | 176,071 | 4.1% |
| DIRT 512 frames | 214,991 | 208,027 | 3.2% |
| VAP 512 frames | 219,118 | 209,095 | 4.6% |
| WTFM 512 frames | 200,232 | 189,833 | 5.2% |
| PERC 512 frames | 174,963 | 161,096 | 7.9% |
| resident service | 743 | 246 | 66.9% |
| MOD LED empty | 34,378 | 4,024 | 88.3% |
| MOD LED full | 46,660 | 5,476 | 88.3% |
| MOD prepare x4 | 35,499 | 23,310 | 34.3% |
| MOD apply | 5,118 | 2,608 | 49.0% |
| CHIP 512 frames | 211,317 | 203,882 | 3.5% |
| SINE 512 frames | 115,093 | 106,207 | 7.7% |
| preset count + last factory slot | 53,262 | 68 | 99.9% |
| start 16 tracks | 390,582 | 125,082 | 68.0% |
| rescan track 16 | 25,158 | 1,564 | 93.8% |
| steady lane block | 676 | 676 | 0.0% |

The scripted stereo synth render retained the same SHA-256 on both M7 targets
(f004e64965904cea14f15b92b700eb88994b5f18333bad584cb08e23e82b9ca3).
This checks that sequence only. Standalone pan and gain modulation now
refresh the mixer gains, and muting one track preserves other tracks'
pending events. These changes intentionally affect playback.

## Live input

PlayEmu ran the packaged binaries with the ACID 303 WT preset and
tools/check_m7_integration.py --live-input --acid303 --play-seconds 12.
One original Play run reported two late counts. This counter includes
both missing sequencer blocks and overdue events. The cause is unresolved.
The repeat passed on both targets with zero late counts and zero SAI
underruns across 9,136 Play and 9,065 Play+ callbacks. Each recorded one
guard cut outside the edits. During the edits the test observed 1,325
and 1,337 callbacks respectively with no guard cuts. The slowest of
seven pad actions took 52 ms to observe on each host run with 50 ms polling.
This does not measure physical control latency. The K66 smoke test also
passed, without the M7 live-input sequence.

A further original Play run with --play-seconds 45 passed with 20,729
callbacks, zero late counts, zero underruns and one guard cut. During
the 1,588 callbacks spanning live edits there were no guard cuts. The
maximum observed ISR took 1,240,800 of 1,747,301 emulated period cycles.

## Tracker CE v1.1.0

See the [sample streaming analysis and other port candidates](TRACKER_CE_1_1.md).

The ACD, DIRT, FAT, PERC, VAP and WTFM binaries match Fly’s previous
Tracker CE pin (`32c72d3`) byte for byte. The release’s overall CPU
figures include changes to Tracker’s mixer and effects. Fly already
stops rendering released voices when the plugin reports inactivity.
A held voice that goes idle now runs the optional `voice_tick_idle`
callback every 128 frames while post-processing continues on silent
input. Legacy plugins without the callback retain full rendering.

To check the factory plugins after building both packages, use a Python
environment with Unicorn and pyelftools. The test reads the release
checkout without building or editing it.

```sh
PSYN_DIR=../tracker-ce/synth/prebuilt \
PATCH_DIR=../tracker-ce/sd-card/System/Synths/Patches \
python3 tests/test_arm_modules.py
```

## Plugin polyphony on Play RT

Each cost is the additional ARM instructions per stereo frame per voice
in Unicorn, rounded to the nearest instruction. The test subtracts an idle
render from a warm 512-frame render at each voice count. It disables CPU
admission for the capacity test. The last column rounds the single-voice
estimate up to tens for scheduling. Slot usage is the plugin arena cursor
in bytes after setup, within a fixed 262,144-byte slot.

| Plugin | Slot bytes | 1 voice | 4 voices | 8 voices | Weight |
| --- | ---: | ---: | ---: | ---: | ---: |
| ACD | 95,832 | 292 | 258 | 252 | 300 |
| FAT | 102,600 | 342 | 308 | 300 | 350 |
| DIRT | 102,000 | 393 | 349 | 340 | 400 |
| VAP | 131,952 | 372 | 337 | 331 | 380 |
| WTFM | 160,944 | 369 | 334 | 327 | 370 |
| PERC | 130,688 | 317 | — | — | 320 |
| CHIP | 85,312 | 396 | 362 | 356 | 400 |
| SINE | 6,864 | 205 | 169 | 163 | 210 |
| PHZ | 180,752 | 412 | 376 | 370 | 420 |

PERC declares one handle. The other tested builds each fit eight.
Different patches, cache misses and SDRAM traffic can change physical
costs. On hardware, compare System Info CYC/FRAME while sustaining the
same patch at each cap and watch CUT and REJ during the densest passage.
The CPU guard uses measured callback timing independently of the table.

The STEP test renders stereo audio from the seven factory binaries. At
eight repeats it checks energy in the last 96 frames of each 224-frame
tick. Each gap must have less than 1% of the energy of either adjacent
attack. The final hit must still have a tail. This catches a continuous
tone even if the MIDI trace has exactly eight note-ons.

## Physical Play check

Keep a backup of the prior PPF and engines. Merge the update into the
card, preserving presets, projects and optional plugins. The [SD card clock switch](IMX_RELEASE.md#cpu-clock-on-imx-boards)
worked on a physical Gen 2 Play. For a sustained-load comparison, run
the same project first without `/Moth/720MHZ.ON` and then with it. Record
CPU and CFG in SYSTEM for each run. The switch keeps the same voltage target.

1. Play a dense project with samples, FM, WT and a plugin. Note initial
   late, underrun and guard counters where available.
2. Turn the panel knobs on STEP, mute one track while another sustains,
   and edit steps. Listen for a missed note, stuck note or interrupted tail.
3. On MOD hold a free cell, turn the main encoder both ways through zero,
   then press Shift while holding for 20-point changes. Release and scroll.
   Check stereo pan on headphones. Shift first and tap to remove the route.
4. Browse a large preset folder while playing, switch pages and repeat
   after warm-up. Check counters and listen for gaps. Opening folders
   and loading files from the card can still block the UI on slow media.
