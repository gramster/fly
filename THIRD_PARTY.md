# Third-party notices

Fly is derived from [Moth](https://github.com/cliffordmanasseh/moth) by Clifford Manasseh and is MIT-licensed (see [`LICENSE`](LICENSE)).  It includes the following
third-party material under its own licence.

## Inter Tight font

- Files: `tools/fonts/InterTight-*.ttf`, and the glyph data generated from them
  by `tools/mkfont.py` (`ui/fonts_data.c`, `ui/fonts_compressed.c`).
- Copyright 2022 The Inter Project Authors (https://github.com/rsms/inter-tight).
- Licence: SIL Open Font License 1.1, full text in
  [`licenses/OFL.txt`](licenses/OFL.txt).

## puff (DEFLATE decoder)

- Files: `ui/puff.c`, `ui/puff.h`.
- Copyright (C) 2002-2013 Mark Adler.  From zlib's `contrib/puff`, version 2.3.
- Licence: the zlib licence, reproduced in `ui/puff.h`.
- This is an altered version: `setjmp()`/`longjmp()` are replaced with GCC's
  `__builtin_setjmp()`/`__builtin_longjmp()` (see the note in `ui/puff.c`).

## SDK

`sdk/` is the separate moth-sdk project (MIT).  Its own third-party notices
are in `sdk/THIRD_PARTY.md`.

## Polyend synth plugin ABI

`apps/composer/plugins/psyn_plugin.h` is the public header from
`synth-plugin-sdk/include/psyn/psyn_plugin.h` at Tracker CE revision
`32c72d39038cba347b3a7f8458779e7ae0a70c4e`. See Part 1 of
[the upstream license](licenses/TrackerCE.txt). The factory synth binaries
have a separate license and are omitted from the repository and kit.
