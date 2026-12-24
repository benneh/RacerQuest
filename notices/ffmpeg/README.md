# FFmpeg SMUSH provenance

The standalone Bl16 decoder in `native/cinematic_video.cpp` and the motion/glyph helpers in `native/sanm_tables.hpp` are adapted from FFmpeg's LGPL-2.1-or-later SMUSH decoder.

- Upstream: https://github.com/FFmpeg/FFmpeg/blob/n7.1.1/libavcodec/sanm.c
- Revision tag: `n7.1.1`
- Upstream source SHA256: `8ba92010e865ca9551c45bd330d7c8f3b2386380d973946b6e169ff03547e832`
- Copyright (c) 2006 Cyril Zorin; (c) 2011 Konstantin Shishkov.
- License text: `COPYING.LGPLv2.1` beside this notice.

Changes: retain the 16-bit Bl16 path only; replace FFmpeg allocation, byte readers, frame wrappers and logging with standalone C++ storage, bounded reads and exceptions; reject unsupported dimensions and rotation values; invalidate decoder history after errors. The motion-vector table and glyph construction retain the original algorithm. `tools/generate_sanm_tables.py` checks the upstream source hash before generating the helper header. The checked-in generated header is sufficient to build; regeneration is optional and requires placing that exact upstream source in `research/ffmpeg-sanm/sanm.c`.

The separate `native/cinematic_stream.cpp` uses the SANM container field layout documented in FFmpeg's `libavformat/smush.c`. No FFmpeg shared library is included in the Quest APK. PyAV 14.2.0 is a development-only reference decoder, installed under `local/python` and excluded from distribution.

The VIMA decoder in `native/cinematic_audio.cpp` and generated `native/vima_tables.hpp` also adapt LGPL-2.1-or-later FFmpeg n7.1.1 code:

- `libavcodec/vima.c`, Copyright (c) 2012 Paul B Mahol; SHA256 `762a3411887847b20d4eea77ee252fd5e00903aaab08be6e9eba113713be7da1`.
- The step table from `libavcodec/adpcm_data.c`, Copyright (c) 2001-2003 The FFmpeg project; SHA256 `47ba6b4638586c34d6f34eaf27e1925a51c1e9a8cc2ae2666e2cb7cdf4638181`.

Changes: standalone interleaved signed PCM output, checked bit reads, bounded allocation and C++ initialization of prediction tables. `tools/generate_vima_tables.py` verifies both source hashes before extracting their constant tables. The checked-in generated header builds without those optional reference downloads.
