# IZ2S

[Russian](README.ru.md) · [Installation](docs/INSTALLATION.md) · [FAQ](FAQ.md) · [Compatibility](COMPATIBILITY.md)

FAQ: [English](FAQ.md) · [Russian](FAQ.ru.md) · [Simplified Chinese](FAQ.zh.md) · [Spanish](FAQ.es.md)

IZ2S combines a PC setup panel and a console application launcher for **Nintendo Switch 2**, using **Civilization VII** as the entry point. This edition is dedicated to Civilization VII. The SmileBASIC 4 edition and its input-device setup are now maintained in the separate [IZ2S-SB4 repository](https://github.com/byizmysh/IZ2S-SB4).

The panel guides SD preparation, PC preparation, connection with automatic save installation, and launch. Once IZ2S is running, PC Link connects the application library and FTP provides file access.

IZ2S supports **LayeredFS** based on **Kaihen 20261128.1** for game mods. It runs on the console without a continuously open PC panel. [Mod setup (Russian)](tools/layeredfs/README.ru.md).

## Requirements

- Nintendo Switch 2 with firmware **23.0.1**.
- The **Nintendo Switch 1 cartridge of Civilization VII, version 1.0.0**.
- A microSD card and card reader for the matching SD package.
- For the first wireless-lobby installation: native Linux x64 / ARM64, a compatible Wi-Fi radio and your own Switch 1 `prod.keys`. Windows and WSL do not provide this initial LDN step.
- Set the console interface to **English** and USB keyboard input to **English (US)** before starting Civilization VII. The exact settings paths are in the [installation guide](docs/INSTALLATION.md).

Firmware, game edition and version are specific requirements; this release does not claim compatibility with other combinations. No Nintendo keys, BIOS, game images or personal saves are included.

## Installation

Download **[IZ2S-0.4.0-linux.zip](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.4.0/IZ2S-0.4.0-linux.zip)** (**191 MiB**) for Linux x64 or ARM64. The installer archive already includes **`iz2sciv-core-sd.zip`** with the console launcher, four applications and their licenses. After extracting the installer, find the SD ZIP next to `install.sh`; no separate SD download is needed. Applications are installed on the SD card. The PC panel has no preinstalled modules. [SHA256 checksums](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.4.0/SHA256SUMS.txt) are included with the release.

### PC panel

Extract `IZ2S-0.4.0-linux.zip` on your PC and open the resulting `IZ2S-0.4.0-linux` folder. Run this command in that folder to install and open the panel:

```sh
sh ./install.sh --launch
```

The installer verifies the files, prepares dependencies, creates an application-menu shortcut and launches the panel. It prints the installed directory, normally under `~/.local/share/iz2s-platform/releases/`. Package installation may require your password. Later, use the **IZ2S 0.4.0** shortcut or run `./start.sh` in the installed folder. Opening the panel again closes its previous session and starts a fresh one.

The normal panel address is `http://127.0.0.1:39540/`. Use the URL opened or printed by the launcher, which includes local session authorization. Preview is available with `./preview.sh` or `node start.cjs --preview --no-open`; it opens a separate temporary port and disables console actions.

### SD card and console

Follow the full procedure for a first installation or migration from IZ2S without LayeredFS. For application or menu updates, see the [update instructions](docs/INSTALLATION.md#updating-an-existing-installation).

1. **SD card:** find `iz2sciv-core-sd.zip` next to `install.sh` and extract its contents into the card root so you get `SD:/iz2s/`. If you need another copy, click **Download SD archive** in the panel. If updating older IZ2S, replace the matching files too. Keep the `Nintendo` folder, other applications, BIOS, games and saves. Safely eject the card.
2. **Prepare PC:** complete the dependency, key and Wi-Fi checks shown by the panel.
3. **Connect and install save:** reboot the console, select English, clear all Civilization VII saves for the selected profile if repeating the full procedure or switching from another loader, and create a fresh wireless lobby. Confirm readiness and press **Connect and install save** once. The panel restores PC Wi-Fi, checks the console loader and installs `IZ2SCIV.Civ7Save` automatically.
4. **Launch IZ2S:** after installing or replacing the launch save, fully restart the console once. Open Civilization VII and select **Load Game**. After `IZ2S CORE IS RUNNING`, close Civilization VII with **HOME → X** and hold **R** while opening a Switch 2 game. Repeat that R-held launch once if needed.

After a full console restart, activate IZ2S through Civ7 → Load Game again; the compatible launch save does not need to be reinstalled. To play Switch 1 or Switch 2 games with mods, launch them normally **without R**.

## Applications and controls

The SD archive includes these applications; other applications can be installed separately.

| Application | Version | Included in SD package |
| --- | --- | --- |
| [IZ2S Cheese](https://github.com/byizmysh/iz2s-cheese) | 0.8.7 | Yes |
| [IZPSX emulator](https://github.com/byizmysh/IZPSX-emulator) | 0.5.3 | Yes |
| [NX2 BreRUN](https://github.com/byizmysh/nx2-brerun) | 0.8.14 | Yes, full-screen NRO |
| Foldrift | 0.3.3 | Yes |

In the launcher, **A** opens the selected application and **X** opens Add app. **R + L3** toggles PC Link; **L + R3** toggles FTP. L3/R3 mean clicking the left/right stick. Enabling FTP on the console and connecting the panel's FTP client are separate states.

Use **R + Up** to select two Split-compatible IZA applications. Press **+ and -** together to open window controls. NX2 BreRUN and other NRO applications open full screen.

NX2 BreRUN 0.8.14 is included at `SD:/iz2s/modules/nx2-brerun/launcher.nro`. Keep its `nup-<title-id>/` and `nsz-<title-id>/` data folders beside the active NRO. This package does not automatically move data from `SD:/switch/nx2-brerun/`.

Application companions, manifests and license files must stay with their launchers. See [application storage and updates](docs/APPLICATIONS.md). The SD package contains only `iz2s/` and does not supply Nintendo keys, BIOS or games.

## Documentation and support

- [Release notes](RELEASE-NOTES.md): Panel fixes, menu startup, graphics cleanup and NRO runtime changes.
- [Compatibility](COMPATIBILITY.md) lists the supported console and host configurations.
- [Source archive for 0.4.0](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.4.0/IZ2S-0.4.0-source.zip) · [Source layout and component origins](SOURCES.md).
- [Support](SUPPORT.md): useful diagnostics without sharing private keys or session tokens.

## Authors, upstream work and licenses

**IZMYSH (@byizmysh)** develops and maintains IZ2S integration and the application adaptations. The console runtime, PC tools and SD applications retain their upstream authorship and licenses.

- **BermTheSequel, pepsipu and kurumuz**: the [ns2jb family](https://gitlab.com/BermTheSequel/ns2jb2) and console connection work.
- **Gezine, ItsNerisma / Nerisma, ave, Kinnay / Yannik Marchand**, and the contributors acknowledged by CivSwitchFS: [CivSwitch](https://github.com/Gezine/CivSwitch), [CivSwitchLDN](https://github.com/ItsNerisma/CivSwitchLDN), [CivSwitchFS](https://github.com/ItsNerisma/CivSwitchFS), its [kaiHEN port](https://github.com/s8n/CivSwitchFS-kaiHEN) and the [LDN library](https://github.com/kinnay/LDN).
- **ouncebrew and contributors**: [kaiHEN](https://github.com/ouncebrew/kaihen), LayeredFS, libkaihen and libounce. **OunceVK, Mesa/NVK/Zink, devkitPro and switchbrew contributors**: graphics and homebrew runtime components.
- **misshexa66 and OunceCake contributors**: [filesystem tools](https://github.com/misshexa66/OunceCake).
- **PCSX-ReARMed and contributors**: the emulator used by IZPSX. **Olmectron**: the nx2-relink and nx2-flow code used by NX2 BreRUN. IZ2S Cheese, IZPSX, Foldrift and NX2 BreRUN keep their component licenses in the SD package at `iz2s/licenses/applications/`.
- **DejaVu/Bitstream, Monocypher, GitHub Octicons, Terser, Acorn and their dependencies' authors**: fonts, signature verification, icons and JavaScript processing. **Node.js, Python, Pillow, uv, OpenSSH, FFmpeg and other host-tool contributors** retain their own notices and terms.

Full credits, including dependencies retained in native components and the source archive, are recorded in [AUTHORS.md](AUTHORS.md) and the [license index](LICENSES/INDEX.md).

`LICENSE` and `COPYRIGHT` cover independently authored IZMYSH code under **GPL-2.0-or-later**. Components with explicit licenses, including the MIT-licensed Foldrift and IZ2S Cheese, retain their own terms. See [LICENSE-SCOPE.md](LICENSE-SCOPE.md), [THIRD_PARTY.json](THIRD_PARTY.json) and [SOURCES.md](SOURCES.md).
