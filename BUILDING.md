# Build and verify IZ2S for Civilization VII 0.4.0

This release targets **native Linux x64 / ARM64 only**. Use Node.js 24 and Python 3 for development checks. The Git checkout contains the verified runtime binaries, component-local production JavaScript dependencies and application build inputs. Unlike the end-user installer, it retains `modules/` and `sources/izps2/` for development and export tests.

This workflow packages existing compatible native components. A complete native rebuild is not claimed; see [SOURCES.md](SOURCES.md).

## Offline checks

```sh
npm run check
node --test tests/release/sd-kit.test.cjs tests/release/stability-defaults.test.cjs tests/release/repository-apps.test.cjs tests/release/bundled-sd.test.cjs tests/release/panel-restart.test.cjs
node --test engines/iz2sciv-core/tools/session.test.cjs engines/iz2sciv-core/tools/iz2s.test.mjs engines/iz2sciv-core/tools/persist-verification.test.mjs
```

The CI workflow also checks Civ7 navigation, save handling, UI, process/session lifecycle, SD validation and the compact Linux package. These checks do not contact a console. The source verifier checks recorded files, native build input/output bindings, descriptors, seven development module fixtures, child-process resources and the four-app SD package. The installer verifier checks the same runtime and SD application bindings with no preinstalled PC modules. Tests reject malformed bundles and changed hashes, preserve the selected IZA/companion bytes, and retain the IZPS2 stability policy in the separate development export.

Before running `tools/prepare-install-kit.test.mjs`, regenerate the matching SD and persistent image from the current runtime. The test deliberately rejects stale generated files from an earlier release:

```sh
IZ2S_KIT_CHECK=$(mktemp -d)
node tools/prepare-install-kit.mjs "$PWD" "$IZ2S_KIT_CHECK/kit"
node --test tools/prepare-install-kit.test.mjs
```

## Build the SD archive

From the repository root:

```sh
node engines/iz2sciv-core/tools/sd-package.mjs
```

This writes `engines/iz2sciv-core/dist/iz2sciv-core-sd.zip` and prints its SHA-256, using this checkout's verified runtime and applications. Keep generated output outside the prepared installation tree. For interface review, `node start.cjs --preview --no-open` opens a temporary local port with console actions disabled. Stop preview and exclude its generated state before sealing a release.

## Package the Linux installer

Run from a verified source checkout. Keep the output outside it and use a new output path:

```sh
IZ2S_PACKAGE_OUT=$(mktemp -d)
node tools/prepare-install-kit.mjs "$PWD" "$IZ2S_PACKAGE_OUT/kit"
python3 tools/release/compact-linux.py \
  --source "$PWD" \
  --sd "$IZ2S_PACKAGE_OUT/kit/iz2sciv-core-sd.zip" \
  --output "$IZ2S_PACKAGE_OUT/IZ2S-0.4.0-linux.zip" \
  --report "$IZ2S_PACKAGE_OUT/package.json"
```

The packager verifies the inventory and every SD member, excludes all PC modules and the IZPS2 development tree, and embeds the complete SD ZIP next to `install.sh`. It retains license notices and relocates the seven hash-bound menu source inputs to `sources/menu-inputs/`; it does not weaken their build bindings. It checks every completed ZIP member and its executable mode. The report contains the final SHA-256 and the excluded file list.

Extract the resulting ZIP, preserve its executable permissions, and run `node distribution/verify.cjs` in the extracted directory. Test `install.sh` into a fresh directory before distributing a candidate. The application library should be empty until a PC module is installed separately; SD export and launch-save preparation must work without recreating `modules/`.

No keys, pairing, console caches, logs or old sessions belong in release archives. Hash updates remain a deliberate step after checking provenance and compatibility. The published 0.4.0 archives retain their original bytes; later README and repository-maintenance changes are not silent replacements of those downloads.

Packaging uses the retained native binaries. A source snapshot alone does not contain all inputs needed for a complete native rebuild. See `distribution/application-origins.json`, native provenance and [SOURCES.md](SOURCES.md). Local packaging does not publish to GitHub or verify a console launch. ARM64 host execution must be tested separately from x64 packaging.
