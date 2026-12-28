# IZ2S 0.7.0 — Linux x64

The PC panel and SD package are separate downloads:

- `IZ2S-0.7.0-linux.zip`: desktop panel, runtime dependencies and menu installation resources.
- `iz2sciv-core-sd.zip`: files for the SD card, with the matching IZ2S 0.7.0 menu.
- `SHA256SUMS.txt`: checksums of both downloads.

## Requirements

This package targets Linux x86_64 with Node.js 20.20 or newer, **system Python 3.14**, `libpython3.14`, and Pillow for that Python installation. The included native Python helper is linked to Python 3.14; this is not a self-contained Python distribution. Native LDN features also require a compatible Wi-Fi adapter, NetworkManager and the permissions described by the panel. The installer does not change system packages or grant network permissions.

## Installation

1. Download both ZIP files and `SHA256SUMS.txt` from the same release. Verify them with `sha256sum -c SHA256SUMS.txt`.
2. Extract `IZ2S-0.7.0-linux.zip` using a tool that preserves Unix permissions and symlinks, such as `unzip`.
3. Copy the separate `iz2sciv-core-sd.zip` **without unpacking it** into the extracted `IZ2S-0.7.0-linux` directory, beside `start.sh`. This enables the panel to use the exact SD package supplied with this release.
4. Open a terminal in that directory and run:

```sh
sh ./install.sh --check
sh ./install.sh --launch
```

The installer creates a separate copy under `~/.local/share/iz2s-platform/releases/` and an application-menu shortcut. Existing installations and their settings are left in place. Use `--prefix /absolute/new/folder` to select the destination, or `--no-desktop` to omit the shortcut. You can also run `./start.sh` directly from the extracted directory.

The panel starts without the separate SD archive. To use it later, copy the ZIP beside `start.sh` in the installation you actually launch. A mismatched archive is rejected.

## SD card and menus

DualBoot is the only installation package. Extract `iz2sciv-core-sd.zip` to the SD root for a new card. For an existing installation use **Update via card reader** in step 1. Extracting the full ZIP over the card resets the startup preference to DualBoot.

- In IZ2S, press **L3 → Library → On startup** and use Left or Right to select **DualBoot**, **IZ2S** or **KaiHEN**. The setting saves automatically.
- **Open KaiHEN Menu** appears only in IZ2S. Use it to open the original menu without changing your startup preference.
- In KaiHEN, open **DualBoot Settings**, select **DualBoot**, **IZ2S** or **KaiHEN** and press **A** to save. **B** cancels.
- Both menus read `iz2s/config/menu-mode.txt`. A new session uses the saved choice. No PC or FTP connection is needed to change it.

DualBoot opens a menu chooser at the start of a new session. After an application launched from IZ2S exits normally, the launcher returns to IZ2S once for that session. The original menu backup is stored under `iz2s/backup/`.

## Library and appearance

The library has Ribbon, grid and list layouts, search, favorites and BreRun shortcuts. `L` and `R` switch tabs; Minus opens search; `A` launches the selected card; `Y` opens details; `X` opens the add menu. `L3` opens Settings, and `L + R3` toggles FTP. Appearance settings include Classic and Mountains themes, background options, accents and motion controls.

`R + Up` opens selection of two compatible applications for Split or Float. Compatibility depends on each application and its required services; programs requiring unsupported graphics or system interfaces may not start. Full-screen application launch remains available.

## Included applications and validation

The separate SD package includes kaiHEN 20261219.1 and the working panel's applications: NX2 BreRun 1.2 and IZ2S Cheese 1.0-11. No personal keys, saves, game dumps, session state or developer caches are included.

Packaging, file identities and desktop startup are checked locally. Console startup, real application compatibility and long-running Split sessions require device testing; local package checks are not console validation.

Run `npm run check` to verify the panel's runtime files. Licenses are included in `LICENSE`, `LICENSES/` and the component directories.
