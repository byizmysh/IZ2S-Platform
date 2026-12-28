# IZ2S 0.7.0 launcher experiments

These local development branches build on the same snapshot, including the working changes in 0.7.0. They share one UI and a stable on-disk profile. Each numbered branch enables the next feature in addition to the preceding ones. The launcher version label stays at 0.7.0.

Use an existing 0.7.0 installation for testing. Each **launcher update** contains only the matching pair `iz2s/iz2s.nro` and `iz2s/assets/app.iza`. Keep the previous pair together in case you want to revert. The existing `iz2s/assets/app.romfs` and all other SD files stay in place. These updates do not change the desktop panel, its bundled release or the system menu.

From this directory, run `python3 -B build-update.py /path/to/new-update.zip` with the archived compiler inputs and SDK available. The tool refuses an existing output path. The full test suite targets the **0.7.0-7** configuration. After building, run `bash native-build/status/tests/personal-check.sh`. Host tests require an available Vulkan device, a C compiler, Python, OpenSSL headers, SPIR-V tools and the local SDK fixtures.

## Try the features in order

1. **Recent launches.** Press **ZL** or tap the clock in the library. The row resolves up to five distinct recent native apps and shortcuts from their stable IDs across the catalog. Select one to launch again. Press **B** or **ZL** to return. The previous page, tab, search and focus are remembered. A launch enters history when the app handoff is accepted. History starts empty and does not preserve running game state.
2. **Collections.** Open **Y → Collections** on an NRO card or game shortcut. Use **A** to mark groups and select **Save collections**. Press **X** on a group to rename it, change the order of a saved member or clear the group. These management actions take effect separately. The three reusable slots start as Weekend, Travel and Play later. From **Favorites**, press **X** to cycle through groups. **B** returns to the pinned list. Pins remain independent.
3. **Card editor.** Open **Y → Edit card**. Use the on-screen keyboard to enter a short title of up to 16 characters. Select **Done** on the keyboard and cycle through the original artwork and three built-in monograms. **Save card** applies the preview. **B** discards it. **Preview original** followed by **Save card** removes the override. Both names remain searchable. The virtual keyboard supports Latin letters, digits and spaces.
4. **Startup.** The cold loading screen can appear before directory traversal. The catalog still checks installed entries before enabling navigation. The disposable metadata index reuses unchanged labels. The launcher also caches packed HD thumbnails for eligible embedded NRO images in the first seven default positions. It reads the source JPEG to validate the cached pixels and skips repeated decoding on a hit. Replacing or removing the cache does not alter applications.
5. **Single-file backup.** Before updating a supported NRO, select **Y → Save app backup**. After an update with a different version, select **Restore backup** and confirm the displayed change. A successful restore consumes that backup. The executable is the only file restored. Keep a separate copy of app data if the update changes its format. The launcher cannot recover an older executable that was never backed up. The limit is 512 MiB. The option is hidden for unsupported layouts or incomplete metadata.
6. **File shortcuts.** Put supported files in `SD:/media/`. Highlight an app known to accept a file argument and choose **Y → Open file with this app**. Use Left and Right to browse and select **Pin shortcut**. Removing the shortcut keeps the original file and handler. See [File shortcuts](MEDIA-SHORTCUTS.md) for supported types, limits and how to change the directory.
7. **Recovery.** After two incomplete starts, the next launch uses the basic List view. Successful menu presentation clears the pending marker. Under **L3 → Library**, highlight **Light mode**. Press **A** to enable or exit it, or **Y** to rebuild the disposable index. When light mode is active the cache is bypassed. It is populated again in the normal view. Saved appearance preferences, apps and pins are retained.

## Data and validation

The launcher stores history in `SD:/iz2s/config/recent.v1`, collection and card overrides in `SD:/iz2s/config/cards.v1`, media references in `SD:/iz2s/config/media-pins.bin`, disposable catalog files under `SD:/iz2s/cache/` and manual app backups in `SD:/iz2s/rollback/`. Missing apps are excluded from the visible lists. A removed collection clears its membership and resets its name without deleting any files.

The host tests exercise native state transitions with device calls stubbed out, synthetic SD fixtures, failure and interruption paths, and the compiled input shader on Vulkan. On the target device, separately check cold and warm startup, touch hit targets, return from an app, a reboot with persisted settings and compatibility with each file handler.

## 0.7.0-48 · Tools and account saves

This launcher update includes the Tools assets. Keep the existing ROMFS. The six Tools tiles are Files, Gallery, Game Saves, Storage, Network and Maintenance.

- Open **Files → Transfers** with the touch button or **+ → Transfers**. It shows local jobs for this session, including copies and backups. Network protocol counters are separate.
- Open **Network → Web Manager** to share files temporarily with a browser on a trusted network. Stop sharing when done. The browser view excludes the game backup directory.
- **Maintenance → Settings backups** covers launcher preferences. **Game Saves** lists existing primary account saves available to the process. No game is launched and no save is written when browsing. The displayed version comes from title metadata when available.
- For an initial device test, use a disposable game profile. Choose **Back up now**, open the newly dated copy, then choose **Verify**. Check that the game and user match. Keep an independent copy off the SD card before testing restore. An access error from the operating system ends the operation.
- Each snapshot in `SD:/iz2s/game-saves/<title>/<user>/` contains a data folder and a CRC32 inventory. CRC32 detects accidental corruption. Use only your own trusted backups. Restore requires the same file and directory names, defaults to Cancel and creates a verified safety copy before requesting write access. It does not create user saves, remove slots or change launch requirements.
- Run `bash tools/test.sh` and `IZ_EMBED_TEST=1 bash tools/test.sh` for host checks. The fixture uses ordinary test files. It does not exercise console account permissions, service availability or filesystem journal commits.

## 0.7.0-49 · Game Saves

This release changes the matching-layout restore rule in build 48. It works with existing user saves only. The library and backup workflows are implemented in IZ2S with [JKSV-NS2](https://github.com/Aster145/JKSV-NS2) as a reference for title data and backup formats.

- Open **Tools → Game Saves**. Use **X** to filter by profile, **Y** to search, and **+** to pin or rename a game, change the sort order, refresh or back up the filtered games. Check both game and player before proceeding. If the system cannot supply a name, identify the game by title ID and assign a local name.
- Select a game and **Back up now**. Select a dated copy to rename it, verify files or archive it. Recover hidden copies under **Import a backup → Archived copies**. Existing IZ2S backups stay in their original location.
- **Copy to PC** creates a ZIP in `SD:/SaveTransfer/`. Use **Connect to PC** to open connection settings and copy the ZIP via FTP or USB MTP. To return it, put it in that folder and choose **Import a backup → From PC** for the same game and player. End transfers before restoring.
- **Import a backup → From JKSV** reads a folder or ZIP under `SD:/JKSV/<game>/`. When JKSV metadata is missing, the file and directory names must match the existing save. **Copy to JKSV** exports an unpacked data folder without JKSV-specific metadata.
- For another local player with a save for the same game, choose **More options → Copy to …**. This creates a separate SD backup. The game may impose its own account restrictions.
- **Restore this copy** compares the backup to current progress. Review all added, changed and removed paths, including newer slots. Continuing requires a second confirmation with Cancel selected. Restore verifies a new safety copy, rechecks for changes and verifies the result before committing. Keep your independent backup.
- Host tests exercise simulated profiles, ZIP and folder interchange, broken archives, file changes after review and recovery from safety copies. Device checks still require a disposable profile. Check actual covers, names, account permissions and compatibility with the intended game before relying on restore.

## 0.7.0-50 · Application launch after Tools

- Open **Tools → Network → Web Manager** on a trusted network. Switch to Apps via the top bar. The server should stop as it does on Back. Ordinary file jobs stay queued across tabs. Do not interrupt an ongoing transfer to launch an application.
- Start Cheese both from **Tools → Maintenance → Updates** and from its app card. Launch Cemu from Apps. Check an application with spaces in its path and a document shortcut. Normal application launches now pass a plain executable path as argv[0] when quoting is unnecessary.
- For troubleshooting, read `SD:/iz2s/launcher-lifecycle.log`. A selected executable should be followed by menu exit and load-app or load-args. The load result is the status of the menu request, not a first-frame acknowledgement from the child. A busy event distinguishes a Tools job (1), USB session (2), or FTP transfer/unavailable monitor (3).
- Host checks cover the Tools queue and arguments. They cannot validate the display of a child application on the console.
