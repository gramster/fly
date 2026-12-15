# What Tracker CE 1.1 changes for Fly

[Tracker CE v1.1.0](https://github.com/polyend/tracker-ce/releases/tag/v1.1.0)
covers more history than the 27 commits since Fly's previous plugin pin
(`32c72d3`). In particular, the six existing factory binaries are
unchanged. Fly reads the release files directly in its ARM tests. No
patched Tracker SDK, firmware build or copy of the proprietary engines
is needed. See the [measurements](PLAYBACK_PERFORMANCE.md#tracker-ce-v110).

## Sample playback

**Fly currently plays samples from RAM.** The 8 KiB reads in
`model/sample_lib.c` spread import over multiple main-loop passes.
The whole WAV must fit the 1 MiB staging area, about 5.94 seconds of
44.1 kHz stereo PCM16 or 11.89 seconds of mono, less the WAV header.
The 12 MiB pool holds the original PCM plus a half-frame-count copy.
ECO keeps the smaller copy. Both modes let the renderer jump directly
to any frame. In particular, reverse, slices, granular reads, loop
crossfades and interpolation all depend on that property.

Tracker introduced hybrid streaming in 1.0. Version 1.1 gives the user
a RAM / Auto / Stream choice. The relevant code is in
[SampleImport.cpp](https://github.com/polyend/tracker-ce/blob/v1.1.0/core/FileManager/SampleImport.cpp),
[mtStructs.h](https://github.com/polyend/tracker-ce/blob/v1.1.0/core/source/mtStructs.h)
and [VoiceStreamManager](https://github.com/polyend/tracker-ce/blob/v1.1.0/core/AudioEngine/VoiceStreamManager.h).
It caches 32,768 attack frames per instrument and uses 16,384-frame
rings per voice, refilled in 4,096-frame chunks. Eight stereo rings
take 512 KiB before scratch space and loop caches. One stereo attack
takes 128 KiB. At normal speed the attack lasts 743 ms and a full ring
lasts 372 ms. Two octaves up, the ring lasts only 93 ms.

Fly's pinned i.MX driver (`sdk/libplay/boards/imx/hal_sd_imx.c`) selects
one-bit operation and offers a 6 MHz fast clock. The raw ceiling is
750,000 bytes/s. Four stereo streams at unity pitch need 705,600 bytes/s
before command, filesystem and scheduling overhead. Start with a single
stream and measure the worst refill gaps before allowing more. The CPU
overclock does not increase this independent card clock.

### Recommended first implementation for Fly

1. Keep RAM as the default for existing projects. Store the preference
   per TAPE RACK slot separately from ECO. Offer Auto at 256 KiB of
   decoded PCM, following Tracker. Show the effective mode and report
   when forced streaming is unavailable. Start with forward one-shots
   and long stems. Keep random-access modes in RAM until their seek,
   interpolation and wrap cases have dedicated tests.
2. Parse the WAV header incrementally before the current staging limit.
   Retain source path, data offset, frame count, channel count and a
   file identity check. Cache the attack once per slot. A playback
   voice needs its own cursor because two pads can trigger the same
   sample at different offsets and pitches.
3. Extend the board adapter in `apps/composer/core/app_samples.c` beyond
   its single sequential file. Schedule bounded foreground reads ahead
   of browsing and autosave. Publish complete frame ranges with a
   generation number so a late read cannot feed a retriggered voice.
   Never open a file, wait on a card, allocate or compact in audio.
   Keep stereo pairs together. On underrun, fade to silence, count the
   event and resume at the current timeline position.
4. Budget against measured **worst-case** card latency on both boards.
   One stereo voice consumes 176,400 bytes/s at unity pitch. Eight
   require 1.41 MB/s before filesystem overhead. Test fragmented FAT32
   and exFAT, concurrent project saves, removal, retriggers, pool
   exhaustion and project changes. Compare clean streamed output
   against RAM playback sample for sample. Require a successful full
   load before destructive editing and preserve the old slot on failure.

## Other release changes worth porting

- **Engine-owned randomization** is a smaller next project. Fly's host
  patch setter is currently a stub. Check the optional API field size
  and flag, apply a seeded randomization to a temporary patch, then
  publish it as one undoable edit including controls above 36.
- **OXIDE** needs a sample-slot provider. Its source is in the release
  SDK. Fly currently rejects sample-dependent engines and its sample
  callback returns false. Define slot ownership, pin PCM across rack
  edits and handle stereo output before listing it. SD streaming alone
  would not supply the stable PCM pointers the plugin expects.
- **Card content checks** could identify mismatched FM/WT sidecars and
  missing project plugins before playback. Keep saved engine IDs stable
  even when browsing names alphabetically. Firmware and SD content
  should be checked together during upgrade and recovery.
- **Audio latency** needs measurement on Play. Tracker changed the
  ordering of its output callback. Measure button-to-DAC delay and
  missed deadlines on Fly before changing its lookahead or DMA queue.
