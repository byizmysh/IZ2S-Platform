# Third-party notices

This inventory covers the NX2 BreRun 0.9 release. Individual source headers and the original license texts give the applicable terms for each component. The archive of the full build also includes the two notices from the Switch 1 importer source snapshot.

## Both build variants

| Component | Use and license |
| --- | --- |
| nx2-relink | The direct-launch runtime is adapted from 0.1.12. MIT. [Source](https://github.com/Olmectron/nx2-relink/tree/v0.1.12) |
| nx2-flow | Loader and shared format routines use MIT. The ported menu archive reader and LayeredFS runner have GPL-2.0-or-later headers. [Source](https://github.com/Olmectron/nx2-flow) |
| kaiHEN stand-in | The original `standin.nso` from nx2-flow v0.6.4. The source is from Olmectron/kaihen revision `b1f31b5a5b137275051c458d2bb230d4fda53cb5`, under GPL-2.0-only. The client headers use ISC. The source, license and provenance are under `standin/`. |
| nx2-layered | Shared LayeredFS and donor helpers inherited through the port. MIT. [Source](https://github.com/Olmectron/nx2-layered) |
| Zstandard | Statically linked decompressor. This build uses the BSD-3-Clause option. The local build headers identify version 1.6.0. [Source and license](https://github.com/facebook/zstd) |
| stb_image | Cover image decoding. The source offers MIT or a public-domain dedication. This distribution retains the MIT notice. [Source and license](https://github.com/nothings/stb/blob/master/stb_image.h) |
| Noto Sans and Noto Sans CJK | The shipped NRO embeds rasterized glyphs. The installed fonts used to generate them identify SIL OFL 1.1 in their license records. [Noto Sans](https://github.com/notofonts/latin-greek-cyrillic) · [Noto Sans CJK](https://github.com/notofonts/noto-cjk) |
| libounce and libnx | Console SDK and runtime. ISC. The installed SDK also includes the MIT notice for mimalloc. [Source and notices](https://github.com/ouncebrew/libounce) |
| OunceVK / Mesa | Switch 2 EGL and GLES. The installed SDK links `libouncevk-gl.a` through its EGL linker script. The package includes Mesa's predominantly MIT licensing notice and a zlib notice. [Source and notices](https://github.com/ouncebrew/ouncevk) |
| devkitA64 standard runtimes | GCC 15.2.0 runtime libraries use GPL-3.0 with the GCC Runtime Library Exception where marked. Newlib 4.6.0 has per-file terms listed in its copyright inventory. [GCC exception](https://gcc.gnu.org/onlinedocs/libstdc++/manual/license.html) · [Newlib](https://sourceware.org/newlib/) |

## Full build with Switch 1 support

| Component | Use and license |
| --- | --- |
| NX BreRun | Statically incorporated import and compatibility runtime. See the snapshot's per-file terms and its bundled `LICENSE-NX-BreRun` notice. |
| SeedSwap | Archive-reading code from the importer snapshot has GPL-2.0-only headers. See `LICENSE-SeedSwap` and `vendor/seedswap-dump/` in the importer source snapshot. |
| FFmpeg | Statically linked libavcodec, libswresample, and libavutil. The actual portlibs were built with `--enable-gpl` and report GPL version 2 or later. [Project terms](https://ffmpeg.org/legal.html) · [Switch port recipe and patches](https://github.com/devkitPro/pacman-packages/tree/master/switch/ffmpeg) |
| dav1d | Statically linked AV1 decoder, portlib version 1.5.0. BSD-2-Clause. [License](https://code.videolan.org/videolan/dav1d/-/blob/1.5.0/COPYING) |
| LZ4 | Statically linked portlib version 1.9.3. BSD-2-Clause for the library. [License](https://github.com/lz4/lz4/blob/v1.9.3/lib/LICENSE) |
| zlib | The Switch portlib is version 1.3.1. The zlib notice distributed with the graphics SDK has the same text. [License](https://github.com/madler/zlib/blob/v1.3.1/LICENSE) |
| Maxwell shader compiler | MPL-2.0 for the compiler source. Its C++ build uses sirit (BSD-3-Clause), SPIRV-Headers (MIT), Boost and range-v3 (BSL-1.0), and fmt (MIT with the upstream notice). [Source and vendored components](https://github.com/DCNick3/shader-compiler-rs/tree/f9f0fbc998279a663d0bc98937a0bde880efc8db) |
| SPIRV-Cross | The compiled core and GLSL sources in the pinned snapshot offer Apache-2.0 or MIT. The notice includes the MIT option for those files. [Source](https://github.com/KhronosGroup/SPIRV-Cross) |

## Build tools and corresponding source

Bash, Python, Pillow, Make, Patch, and the SDK host tools run on the build machine. The release includes the generated font atlas and icon, plus the NRO. Host executables and Python packages are not shipped with it.

The repository tree contains NX2 BreRun's source and build scripts. A complete corresponding-source distribution for the combined NRO also needs the exact incorporated NX BreRun and SeedSwap sources, the modified shader compiler inputs, and the sources and patches matching the linked Switch FFmpeg build and applicable SDK components. This inventory and the ZIP's notices document the inputs. The local release export has not been verified as a complete corresponding-source bundle.
