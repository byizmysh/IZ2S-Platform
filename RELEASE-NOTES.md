# IZ2S 0.4.0

IZ2S 0.4.0 updates the PC panel and console launcher together. It integrates LayeredFS, includes NX2 BreRUN 0.8.14 and provides the matching SD files inside the Linux installer.

## PC panel

- Updated the panel, browser title, application-menu shortcut, package metadata and visible console menu to **0.4.0**. The panel uses local port **39540**.
- The Linux installer includes the matching SD archive. After extracting `IZ2S-0.4.0-linux.zip`, find `iz2sciv-core-sd.zip` next to `install.sh`. **Download SD archive** in the panel provides the same file.
- The installation flow uses a launch save matched to the included runtime. Instructions distinguish the full restart after save installation from **HOME → X** after activation through Load Game.
- Opening the PC panel again closes its previous session and starts a fresh one.
- The installer contains no preinstalled PC modules. NX2 BreRUN 0.8.14 is stored once, inside the SD archive; on-demand export uses that verified copy. Connection checks, cancellation handling, FTP and PC Link are retained. Their protocols and ports are unchanged; use one active PC Link instance per PC.

## LayeredFS

- Integrated the LayeredFS system environment based on **Kaihen 20261128.1**.
- After **Civ7 → Load Game → IZ2S CORE IS RUNNING**, close Civilization VII with **HOME → X**. LayeredFS becomes available after Civ7 has fully closed.
- Hold **R** while launching a Switch 2 game to open IZ2S. Launch ordinary Switch 1 and Switch 2 games **without R** for mods. The environment identifies the launched game; mod files must still match that game and version.
- LayeredFS runs on the console. No separate PC server or continuously open panel is required after installation. After a full console restart, activate the environment through Load Game again.

## Menu startup and graphics cache

- The visible launcher version is **0.4.0**. The first launch after updating may compile a new graphics cache once.
- Retained deferred artwork, selected-tile priority and catalog reuse. No permanent SD scanner or additional artwork thread is introduced.
- IZA header and tile CRC checks, GPU/driver identity, cache size bounds and payload SHA-256 validation remain enabled.

## Graphics resource cleanup

Graphics resource cleanup and Split shutdown through **HOME → X** are retained.

## NRO runtime and shared libraries

- Retained `DT_NEEDED` dependency loading, dynamic linking, NRO session cleanup and ABI validation. Libraries load only when requested.
- SD verification and checksum-bound manifests remain enabled. The embedded IZA runtime is preserved.
- NRO applications run full screen. Experimental NRO Split remains disabled; IZA Split retains its established runtime and shutdown behavior.

## NX2 BreRUN 0.8.14

- Updated the SD-bundled NRO from **0.7.0 to 0.8.14**.
- Uses `SD:/iz2s/modules/nx2-brerun/launcher.nro`.
- Keep `nup-<title-id>/` and `nsz-<title-id>/` data folders beside the active NRO. Data from `SD:/switch/nx2-brerun/` is not moved automatically.

## Package and upgrade

- Both the panel and launcher use **0.4.0**. **`IZ2S-0.4.0-linux.zip` already contains the SD archive**; no separate SD download is required.
- The SD kit includes **IZ2S Cheese 0.8.7, IZPSX 0.5.3, Foldrift 0.3.3 and NX2 BreRUN 0.8.14**. Other applications are installed separately. Application development sources are provided in the source archive.
- No console-specific graphics cache, keys, BIOS, games, personal saves or user settings are included.
- First installation or migration from IZ2S without LayeredFS requires the complete SD kit and its matching launch save installed through the panel. Updating only the menu is insufficient.
- Linux x64 and ARM64 remain the installation targets. Windows, WSL and macOS are not supported installation targets.

---

# IZ2S 0.3.5

IZ2S 0.3.5 updates the PC panel and console launcher together. It improves menu startup, makes graphics resource cleanup more robust, adds on-demand shared libraries for compatible NRO applications, and fixes the PC connection check that could stop with `ModuleNotFoundError: No module named 'send_js'`.

## PC panel

- Fixed the Linux connection check after restoring PC networking. It no longer imports `send_js` from a removed component or starts a Python subprocess just to check the console connection.
- The check now uses the same bounded TCP protocol probe as device discovery. It requires the expected unique response, rather than treating an open port as a successful connection.
- Cancelling a connection check closes its socket. A timeout or an unexpected response invalidates an earlier ready state instead of leaving the panel ready to continue with an unverified connection.
- Added the network session and shared discovery entry points to release integrity checks. These files are used by child processes and were not covered by ordinary descriptor discovery alone.
- Updated the panel, browser title, shortcut, package metadata, SD archive metadata and four UI dictionaries to 0.3.5. The browser title keeps the current version when switching sections. The new installation uses local port 39535 and a version-specific desktop shortcut.

## Menu startup and graphics cache

- Split catalog discovery from tile artwork preparation. The first pass validates application metadata and prepares the first tile. Other NRO icons and ordinary IZA artwork can load after the first displayed frame.
- Deferred artwork runs one item at a time while the menu has no input to handle. The selected pending tile has priority. No additional worker thread or permanent background scanner is created.
- Applications remain selectable while their artwork is loading. Existing managed-application validation and launch-time checks remain in place.
- A catalog change cancels old artwork tasks. Before using a deferred IZA tile, the launcher checks its header again and verifies the tile CRC. Invalid artwork keeps its placeholder rather than publishing unchecked pixels.
- Added a separate `catalog_artwork_ready` timing mark alongside `first_present`, so menu visibility and completion of decorative loading can be measured separately.
- Added a Vulkan cache format keyed by the actual shader sections in their roles, rather than every byte of the IZA container. Changes to unrelated menu data do not invalidate that new cache.
- Existing cache files are accepted only when their original exact-image key matches. Migration is saved during idle time; the old cache stays available for rollback.
- GPU identity, driver identity, cache headers, size bounds and payload SHA-256 remain checked. Shader or driver changes still require compilation. Cache handling does not relax SD package verification.
- The visible launcher version is now **0.3.5**, with a wider, centered version badge. This shader change can trigger a one-time menu compilation on the first launch of 0.3.5.

## Graphics resource cleanup

The embedded IZA Vulkan driver includes six targeted OunceVK fixes, while retaining the established driver and launcher startup path.

- GPU memory whose unmap or release failed is kept out of the reuse pool.
- Slow memory requests are allowed to complete without blindly submitting the same operation again.
- Ownership records, sparse views and virtual address reservations survive failed teardown, allowing a later valid cleanup instead of premature reuse.
- A partially released sparse mapping keeps its remaining chunks until the surviving ranges have been remapped.
- Failed sparse views are retired as a whole instead of reconstructing fragments of an invalid view.
- Swapchain cleanup releases image acquisitions that were never presented.

## NRO runtime and shared libraries

- Added an expandable RO image list and explicit release of the images belonging to a completed NRO session.
- Image release follows thread and JIT cleanup. If release cannot be confirmed, the loader does not reuse the affected staging memory.
- Added dependency loading through `DT_NEEDED` and runtime dynamic linking support. Libraries are searched for in the application's directory, then in `SD:/iz2s/lib`.
- Included eight matching shared libraries from the reviewed KaiHEN release: `libounce`, `libstdc++`, `libouncevk`, `libouncevk-gl`, `libvulkan`, `libEGL`, `libGL` and `libGLESv2`.
- Compatible dynamic NRO applications can use the libraries' C++ runtime, Vulkan/GL/EGL/GLES and AudioIn interfaces. Libraries load when requested; the menu does not load all eight at startup.
- Ordinary NRO load failures can return to the menu after successful cleanup. Failed cleanup stops reuse and leaves a diagnostic record.
- Added readable menu messages for NRO ABI errors 2346-0200 through 2346-0206 and cleanup diagnostics in `/iz2s/log/hen/nro-cleanup.txt`.
- NRO applications still run full screen. This release does not restore NRO Split or add the new shared-library interfaces to the IZA ABI. IZA Split retains its established embedded runtime.

## NX2 BreRUN 0.7.0

- Updated the bundled NRO, PC library package and verified App Store download to [NX2 BreRUN 0.7.0](https://github.com/byizmysh/nx2-brerun/releases/tag/v0.7.0). The original release binary and license are preserved.
- Includes resumable browser transfers, a scrolling game library, per-game settings, save backups and expanded diagnostics.
- Keeps the existing `iz2s/modules/nx2-brerun/launcher.nro` installation path, so this module update replaces the installed program without renaming its data directory. Keep existing game data folders beside it.
- This is an in-place package update within IZ2S 0.3.5. The launcher, runtime libraries and boot compatibility are unchanged by the NX2 update.

## Package and upgrade

- Both the panel and launcher use version **0.3.5**. `IZ2S-0.3.5-linux.zip` contains the Linux installer and the matching `iz2sciv-core-sd.zip` next to `install.sh`.
- The SD kit still includes IZ2S Cheese 0.8.7, IZPSX 0.5.3, Foldrift 0.3.3 and NX2 BreRUN 0.7.0. NX2 BreRUN is updated from 0.6.0; the other three application binaries are unchanged. IZPS2 remains a separate library download; its local export retains `vu-split-persist-off.flag`.
- Runtime libraries, licenses, native build inputs and outputs, package inventories and SD hashes are shipped as a consistent set. No console-specific GPU cache, keys, BIOS, games or user state is included.
- Compared with the published 0.3.4 package, the RO component has changed. Use the complete SD package and a launch save compatible with that runtime. Updating only the menu is insufficient for that migration.
- Linux x64 and ARM64 remain the package targets. Windows installers, the old standalone CivSwitch engines and VacooTube remain excluded.
