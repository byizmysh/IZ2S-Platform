IZ2S LayeredFS system candidate 2 — 2026-11-29

Base: 239cd43de9b435ddd076e01cd4ce129b1918cf69
Upstream: ouncebrew/kaihen tag 20261128.1
Commit: 455b5ac3810d0eae2316472a84b724f68d19a90b

Imported: bootstrap, HEN, RO, common, libkaihen and LayeredFS resident sources.
upstream-files.json binds the original upstream files. Only three files have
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

The stage-2 embedded game/main, menu IZA, RomFS, libraries and game/exefs.nsp
remain byte-identical. system-build.json binds the three new native outputs,
all source inputs and every preserved package file. distribution/verify.cjs
checks this in addition to the unchanged menu source binding and runtime hashes.
The boot ABI is unchanged; all three fixed boot-anchor hashes change. Matching
launch save required: boot revision iz2s-0.3.5-layeredfs-2. Saves from 239cd43d
must refuse the new anchors. System-1 native outputs reproduce byte for byte;
revision 2 updates the saved JS ownership guard and progress diagnostics. Its
new save is required to use those JS changes, not to change the native ABI.
No console validation or fix for 2162-0002/Load Game is claimed.

Tests (LIBOUNCE points to libounce-nx/nx with host-test TLS headers):
LIBOUNCE=/path/to/libounce/nx sh sources/layeredfs-stage3/hen/test.sh
LIBOUNCE=/path/to/libounce/nx sh sources/layeredfs-stage3/ro/test.sh
make -C sources/layeredfs-stage3/layeredfs test LIBOUNCE_NX=/path/to/sdk/libounce A64_PREFIX=/path/to/sdk/devkitA64/bin/aarch64-none-elf-
node sources/layeredfs-stage3/verify.cjs

User guide: tools/layeredfs/README.ru.md
Upstream design: layeredfs/README.md and hen/README.md
License: upstream LICENSE (GPL-2.0-only), libkaihen/LICENSE (ISC).
