# Source layout and notices

The root tree contains the 0.5.0 Civilization VII PC panel, runtime JavaScript, installers, descriptors, resources and retained native source files. Production JavaScript dependencies remain next to their owning components, with their licenses. The development source tree retains `modules/`, `sources/izps2/` and `sources/applications/` for development. The Linux installer excludes PC modules and the IZPS2 development tree; it installs console applications through the embedded SD ZIP.

`sources/izpsx/`, `sources/izps2/` and `sources/applications/iz2s-cheese/` retain the published source trees for IZPSX 0.5.3, IZPS2 0.5.0 and IZ2S Cheese 0.8.7, including original authors, licenses, dependencies and build records. Exact upstream tags and downloaded archive checksums are recorded in `distribution/application-origins.json`. IZPSX and Cheese prebuilt launchers and companions retain the official IZA bytes. IZPS2 uses the explicitly recorded stability overlay; its hashes and retained diagnostics are recorded in distribution/application-origins.json. The module catalog's shader/native sections and icon are extracted from those same images for library metadata.

The IZPS2 source release records inherited toolchain inputs and states that a complete clean native rebuild is pending. That upstream limitation is preserved. No BIOS or game images are supplied.

`sources/native-cheese/` retains the historical native Cheese integration patch and its original build recipe as provenance for inherited runtime work. The console menu retains its hash-bound Cheese source inputs under `modules/iz2s-cheese/switch/`; in the Linux installer those same hash-bound files are under `sources/menu-inputs/iz2s-cheese/switch/`. They are recorded as inputs for the packaged menu binary, not the separately updated Cheese 0.8.7 IZA.

The native runtime has inherited build inputs outside this checkout. The current menu includes the lifecycle audit changes and the Civ7-UI shader-cache replacement fix. Removed SB4 installer and input-device firmware files are not part of the current runtime distribution; their earlier source and notices remain in Git history where applicable. The current menu build record binds its recorded sources and outputs by hash. Historical source snapshots for unchanged binaries are retained under `sources/runtime-build/`; other inherited native build records do not describe every current output. This snapshot is **not a complete corresponding-source archive for the entire native runtime and firmware**, and a clean full native rebuild is not claimed. These gaps are not resolved by including upstream links or license texts. Existing notices and source obligations remain applicable.

CivSwitchLDN and CivSwitchFS runtime sources, their original notices, and locally integrated changes remain under `engines/iz2sciv-network/` and `engines/iz2sciv-core/`.

This release contains only a Linux installation asset; Windows installers and bundled Windows host executables are excluded.

See [LICENSE-SCOPE.md](LICENSE-SCOPE.md), [AUTHORS.md](AUTHORS.md), [THIRD_PARTY.json](THIRD_PARTY.json), and [LICENSES/INDEX.md](LICENSES/INDEX.md). Publishing this snapshot does not relicense third-party code or imply that missing permission has been granted.

## New runtime components in 0.3.5

`sources/nro-runtime-stage2/` contains the integrated RO, homebrew loader and dynamic-link support, upstream attribution, library identities and host tests. `sources/run32-launcher/status/menu-startup-build.json` records the final 0.3.5 menu and runtime builds. Earlier build records remain as provenance for their named revisions.

`sources/ouncevk-stage1/` contains the six applied graphics cleanup patches, original commit attribution, the static archive used for IZA, input hashes and host cleanup tests. `sources/nro-runtime-stage2/shared-libraries.json` lists the eight unmodified shared libraries from KaiHEN 20261127.1. Their license texts are under `engines/iz2s-core/runtime/package/licenses/`, including the GCC Runtime Library Exception and the shared OunceVK notices. These added records do not remove the complete-runtime rebuild limitations stated above.

## Historical baseline: release 0.4.2

This version starts from IZ2S 0.4.1 load-game-opt1, commit `66e686c807e8364299db7ee28f5da4a9939fa04c`. Its Load Game JavaScript logic is preserved; only the launch revision identifier changes to `iz2s-0.4.2-kaihen-20261201`. `engines/iz2sciv-core/startup-build.json` records those inputs. The later opt2 changes are not included.

`sources/layeredfs-stage3/` contains the Kaihen 20261201 sources pinned to `75a072bef5a611182dba22a8612d200f64edc55f`, with explicit IZ2S path overrides, the Civ7 exit barrier and legacy disabled-marker compatibility. `engines/iz2s-core/runtime/system-build.json` binds the HEN, RO, bootstrap and optional attach outputs. `sources/run32-launcher/status/remote-launch-build.json` records the native menu update and the byte-identical reproduction of its previous menu and host baseline. The launcher retains the load-game-opt1 script from `66e686c807e8364299db7ee28f5da4a9939fa04c`. Historical validation records retain the versions and hashes actually tested.

## Release 0.5.0

The shared console environment uses KaiHEN 20261201.1, commit `605b6ba6066fb38fa6f451a872113ab4632a59fc`, and HEN protocol 14. `engines/iz2s-core/runtime/system-build.json` records its sources and binary identities. The panel and the SD kit use the same environment and boot contract. The official KaiHEN frontend is downloaded separately.

`sources/run32-launcher/status/menu-0.5.0-build.json` and `engines/iz2s-core/runtime/menu-build.json` bind the current menu sources, native executable, IZA image and ROMFS. The current menu includes Options, bounded card animation and the retained rendering and cleanup changes. The preceding sections describe historical inputs, not the current release versions.

## Bundled NX2 BreRun 0.9.0

The unmodified release NRO, `standin.nso`, and their licenses come from `nx2-brerun-v0.9.zip`. The release uses NACP version `0.9` (0.9.0) and is based on development build `0.9.36`, source commit `44d44778251764fc27941f5877b94c69209a7d3b`. `modules/NX2BreRUN/PROVENANCE.json` (at `LICENSES/applications/NX2BreRUN/PROVENANCE.json` in the Linux installer) records the release archive and executable SHA-256. The executable is included once, inside the embedded SD ZIP. Source-to-binary reproducibility is not asserted by this package update.
