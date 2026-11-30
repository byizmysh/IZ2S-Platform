# Source layout and notices

The root tree contains the 0.4.0 Civilization VII PC panel, runtime JavaScript, installers, descriptors, resources and retained native source files. Production JavaScript dependencies remain next to their owning components, with their licenses. The source archive retains `modules/`, `sources/izps2/` and `sources/applications/` for development. The Linux installer excludes PC modules and the IZPS2 development tree; it installs console applications through the embedded SD ZIP.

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

## Release 0.4.0

`sources/layeredfs-stage3/` contains the Kaihen 20261128.1 integration and explicit IZ2S overrides; its system build inputs/outputs remain unchanged. The new version-badge fragment is built with `sources/run32-launcher/build.cjs`; `sources/run32-launcher/status/release-0.4.0.json` records the shader rebuild and preserved IZA/native sections. Historical 0.3.5 build records continue to describe the retained native host. The boot revision intentionally stays `iz2s-0.3.5-layeredfs-3`. This is not a full native runtime rebuild.

## Bundled NX2 BreRUN 0.8.14

The unmodified local NRO and its three license notices come from the recorded 0.8.14 ZIP. `modules/NX2BreRUN/PROVENANCE.json` in the source archive (or `LICENSES/applications/NX2BreRUN/PROVENANCE.json` in the Linux installer) binds both inputs by SHA-256. Its build checkout contains uncommitted changes and no immutable source snapshot accompanied this binary; the present checkout HEAD is not claimed as its exact build source. Full corresponding-source and rebuild verification for this component remain pending before publication.
