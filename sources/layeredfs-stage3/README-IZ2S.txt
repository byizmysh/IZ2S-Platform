IZ2S LayeredFS system sources — kaiHEN 20261201.1, protocol 14

Initial IZ2S base: 239cd43de9b435ddd076e01cd4ce129b1918cf69
Current upstream: ouncebrew/kaihen tag 20261201.1
Commit: 605b6ba6066fb38fa6f451a872113ab4632a59fc

Imported: bootstrap, HEN, RO, common, libkaihen and LayeredFS resident sources.
upstream-files.json binds the original upstream files. Four files have
IZ2S runtime-path substitutions, listed in iz2s-path-overrides.json. Mod and
status paths remain /kaihen/ as documented by upstream. No hbmenu substitution.

Rebuild in a fresh external directory:
python3 sources/layeredfs-stage3/build.py --sdk /path/to/devkitpro --output /tmp/iz2s-system-build
The SDK must provide devkitA64, libounce and tools/elf2nso. Exact SDK hashes and
compiler identity are in engines/iz2s-core/runtime/system-build.json. The script
verifies upstream inputs, compiles bootstrap/HEN/RO and both resident images,
and writes an output record. It does not deploy or regenerate integrity seals.

The HEN embeds both resident binaries (source/layeredfs_images.S). FS build
qualification and resident self-tests are upstream code, not a status-only UI.
No plugin is required; the bootstrap skips an old plugin named layeredfs to
avoid installing duplicate hooks. New RO implements the required private FS
mapping/patch operations and preserves existing NRO/JIT commands and cleanup.

The protocol 14 source update leaves the current IZ2S game loader, menu IZA,
RomFS and shared libraries untouched. system-build.json binds native outputs,
source inputs and every preserved package file; distribution/verify.cjs checks
them before an SD package is made.
The upstream 20261201.1 update adds protocol 14 command 27,
GetFilesystemProcess, and changes only HEN and libkaihen sources. A build of
20261201 and 20261201.1 with the same SDK produced identical bootstrap, RO,
attach and resident images. HEN changes and therefore the boot anchor and SD
manifest must be updated together. The Civ7 launch save must match the new
anchor before installation. No console validation is claimed here.

Tests (LIBOUNCE points to libounce-nx/nx with host-test TLS headers):
LIBOUNCE=/path/to/libounce/nx sh sources/layeredfs-stage3/hen/test.sh
LIBOUNCE=/path/to/libounce/nx sh sources/layeredfs-stage3/ro/test.sh
make -C sources/layeredfs-stage3/layeredfs test LIBOUNCE_NX=/path/to/sdk/libounce A64_PREFIX=/path/to/sdk/devkitA64/bin/aarch64-none-elf-
node sources/layeredfs-stage3/verify.cjs

User guide: tools/layeredfs/README.md
Upstream design: layeredfs/README.md and hen/README.md
License: upstream LICENSE (GPL-2.0-only), libkaihen/LICENSE (ISC).
