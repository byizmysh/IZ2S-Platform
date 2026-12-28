# IZ2S

[Installation](#installation) · [IZ2S 0.7.0 release](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.0) · [FAQ](FAQ.md) · [Compatibility](COMPATIBILITY.md)

FAQ: [English](FAQ.md) · [Russian](FAQ.ru.md) · [Simplified Chinese](FAQ.zh.md) · [Spanish](FAQ.es.md)

<p align="center">
  ☕ <strong>If you like my work, you can buy me a coffee.</strong> Thank you for your support!
</p>

<p align="center">
  <img src=".github/support.png" width="740" alt="Donation QR codes for USDT (TRC-20), DOGE, ETH and BTC">
</p>

<p align="center">
  <strong>USDT TRC-20:</strong> <code>TXsLnDZqmFHopHpwuuboubTQwfdQDmEyQt</code><br>
  <strong>DOGE:</strong> <code>D7fGmiXNNKNYi9J3aV3tyAfzk78Dz9zGbd</code><br>
  <strong>ETH:</strong> <code>0xaFE5B930ED9C233aBaEeFD7F08b5eD95041D6033</code><br>
  <strong>BTC:</strong> <code>bc1qyrudksxgh7r6va5r26ee9gnpqlemmz06peeq84</code>
</p>

---

IZ2S combines a PC setup panel and a console application launcher for **Nintendo Switch 2**, using **Civilization VII** as the entry point. This edition is dedicated to Civilization VII. The SmileBASIC 4 edition and its input-device setup are now maintained in the separate [IZ2S-SB4 repository](https://github.com/byizmysh/IZ2S-SB4).

The panel guides SD preparation, PC preparation, connection with automatic save installation, and launch. Once IZ2S is running, the panel uses FTP to manage files and applications on the microSD card.

**IZ2S 0.7.0 uses one combined installation: the IZ2S launcher now runs on top of KaiHEN.** The [SD package](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/iz2sciv-core-sd.zip) includes **IZ2S + KaiHEN 20261219.1** from [SeanHeuc/kaihen](https://github.com/SeanHeuc/kaihen); no separate KaiHEN download is needed. **Completely remove the previous IZ2S build before installing this package**, after backing up your personal data. See [Installation](#installation) below.

Version **0.7.0** adds built-in **USB MTP**, **Tools** for files, screenshots and game-save backups, and expanded library organization and maintenance.

![IZ2S 0.6.0 console launcher with the Mountains theme](docs/images/iz2s-launcher-0.6.0.jpg)

## Requirements

- Nintendo Switch 2 with firmware **23.0.1**.
- The **Nintendo Switch 1 cartridge of Civilization VII, version 1.0.0**.
- A microSD card and card reader for the matching SD package.
- For the first wireless-lobby installation: native Linux x64 / ARM64, a compatible Wi-Fi radio and your own Switch 1 `prod.keys`. Windows and WSL do not provide this initial LDN step.
- Set the console interface to **English** before starting Civilization VII. See the [installation guide](docs/INSTALLATION.md) for the menu path.

Firmware, game edition and version are specific requirements; this release does not claim compatibility with other combinations. No Nintendo keys, BIOS, game images or personal saves are included.

## Installation

**The IZ2S launcher now runs on top of KaiHEN.** [iz2sciv-core-sd.zip](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/iz2sciv-core-sd.zip) already includes **IZ2S + KaiHEN 20261219.1** from [SeanHeuc/kaihen](https://github.com/SeanHeuc/kaihen). Install this single combined SD package; there is no separate IZ2S or KaiHEN installation to choose. **DualBoot, IZ2S and KaiHEN** are startup-menu choices available after installation.

1. **If an older IZ2S build is on the SD card, remove it completely first.** Back up the card and any personal files stored inside the old installation, then remove the previous IZ2S build. Do not merge this release into it or reuse its launcher and system files. Keep the `Nintendo` folder and personal applications, saves and other user data; do not format the card. If IZ2S has never been installed on this card, skip this cleanup step.
2. Download one PC package — [**Full**](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/IZ2S-0.7.0-linux-full.zip) or [**Lite**](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/IZ2S-0.7.0-linux-lite.zip) — for Linux x86_64 or ARM64, plus [iz2sciv-core-sd.zip](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/iz2sciv-core-sd.zip). Both PC packages install the same panel and use the same SD archive.
3. **Extract the contents of [iz2sciv-core-sd.zip](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.7.0/iz2sciv-core-sd.zip) directly into the root of your microSD card.** The resulting paths must include `SD:/iz2s/`, `SD:/kaihen/`, `SD:/switch/` and `SD:/hbmenu.nro`. Do not leave the ZIP itself on the card or put its contents inside an extra enclosing folder. Keep the existing `Nintendo` folder and personal files.
4. Extract the **Linux Full or Lite ZIP on your PC**. Open a normal desktop terminal in the extracted folder containing `install.sh` and run:

   ```sh
   sh ./install.sh
   ```

   Run it as your normal user. The installer selects x86_64 or ARM64 automatically, prepares missing system packages with administrator authorization, creates the **IZ2S 0.7.0** application shortcut and opens the panel in your existing browser. Full includes Node.js, Python and application dependencies. Lite checks installed dependencies first, reuses compatible versions and automatically downloads missing components from official sources; verified downloads are cached and reused.


The PC panel and SD package are separate downloads. Place the intact SD ZIP beside the top-level `install.sh` before installation, or beside the installed `start.sh` later, to make it available in the panel. Full and Lite check the SD package's own manifest rather than requiring one fixed SD ZIP checksum.

**Later updates:** once the card has been migrated to this combined IZ2S/KaiHEN installation, use **Update via card reader** in the panel to preserve applications and the saved startup choice. This update option does not replace the required cleanup when moving from an older IZ2S build. A fresh SD installation starts with DualBoot selected.

## Applications and controls

The **`iz2sciv-core-sd.zip`** release download includes the console environment, launcher and these applications. Other applications can be installed separately.

| Application | Version | Included in SD package |
| --- | --- | --- |
| [IZ2S Cheese](https://github.com/byizmysh/iz2s-cheese) | 1.0 | Yes |
| [NX2 BreRun](https://github.com/byizmysh/nx2-brerun) | 1.3 | Yes, full-screen NRO |
| OunceShell | Bundled with KaiHEN | Yes |

In the launcher, **A** opens the selected application, **X** opens Add, **L3** opens Settings, and **−** opens Search. Enabling FTP on the console and connecting the panel to it are separate steps.

Open **L3 → Connection** and press **Y** to toggle USB MTP. Use **L** or **R** to switch between All, Games, Apps and Tools. Tools includes Files, Gallery, Game Saves, Storage, Network and Maintenance.

**Split remains hidden and experimental in 0.7.0.** Full-screen compatibility does not establish Split/Float compatibility. NX2 BreRun opens full screen.

**NX2 BreRun 1.3** provides game shortcuts in the IZ2S library and is installed at `SD:/switch/nx2-brerun/nx2-brerun.nro`. See the [NX2 BreRun project](https://github.com/byizmysh/nx2-brerun) for supported games and formats.

Application companions, manifests and license files must stay with their launchers. See [application storage and updates](docs/APPLICATIONS.md). The two menus share compatible NRO applications in `SD:/switch/`.

## Documentation and support

- See the changes in the launcher, DualBoot and the PC panel in the [IZ2S 0.7.0 release notes](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.0).
- [Compatibility](COMPATIBILITY.md) lists the supported console and host configurations.
- [Source layout and component origins](SOURCES.md).
- [Support](SUPPORT.md): useful diagnostics without sharing private keys or session tokens.

## Authors, upstream work and licenses

**IZMYSH (@byizmysh)** develops and maintains IZ2S integration and the application adaptations. The console runtime, PC tools and SD applications retain their upstream authorship and licenses.

- **BermTheSequel, pepsipu and kurumuz**: the [ns2jb family](https://gitlab.com/BermTheSequel/ns2jb2) and console connection work.
- **Gezine, ItsNerisma / Nerisma, ave, Kinnay / Yannik Marchand**, and the contributors acknowledged by CivSwitchFS: [CivSwitch](https://github.com/Gezine/CivSwitch), [CivSwitchLDN](https://github.com/ItsNerisma/CivSwitchLDN), [CivSwitchFS](https://github.com/ItsNerisma/CivSwitchFS), its [kaiHEN port](https://github.com/s8n/CivSwitchFS-kaiHEN) and the [LDN library](https://github.com/kinnay/LDN).
- **ouncebrew and contributors**: [kaiHEN](https://github.com/ouncebrew/kaihen), LayeredFS, libkaihen and libounce. **OunceVK, Mesa/NVK/Zink, devkitPro and switchbrew contributors**: graphics and homebrew runtime components.
- **SeanHeuc and contributors** maintain the [KaiHEN fork bundled with IZ2S 0.7.0](https://github.com/SeanHeuc/kaihen).
- **kurumuz and contributors** ported VitaShell by **TheOfficialFloW** as [OunceShell](https://github.com/kurumuz/ounceshell). OunceShell includes FTP code from [mtheall/ftpd](https://github.com/mtheall/ftpd).
- **misshexa66 and OunceCake contributors**: [filesystem tools](https://github.com/misshexa66/OunceCake).
- **PCSX-ReARMed and contributors** wrote the emulator used by IZPSX. **Olmectron** authored the nx2-relink and nx2-flow code used by NX2 BreRun. **TotalJustice** authored the [ftpsrv code used by NX2 BreRun](https://github.com/TotalJustice/ftpsrv).

The 0.7.0 SD package includes license notices for KaiHEN and OunceShell under `licenses/`, and component notices for IZ2S Cheese and NX2 BreRun under `switch/iz2s-cheese/licenses/` and `switch/nx2-brerun/licenses/`.
- **DejaVu/Bitstream, Monocypher, GitHub Octicons, Terser, Acorn and their dependencies' authors**: fonts, signature verification, icons and JavaScript processing. **Node.js, Python, Pillow, uv, OpenSSH, FFmpeg and other host-tool contributors** retain their own notices and terms.

Full credits, including dependencies retained in native components, are recorded in [AUTHORS.md](AUTHORS.md) and the [license index](LICENSES/INDEX.md).

`LICENSE` and `COPYRIGHT` cover independently authored IZMYSH code under **GPL-2.0-or-later**. Components with explicit licenses, including the MIT-licensed Foldrift and IZ2S Cheese, retain their own terms. See [LICENSE-SCOPE.md](LICENSE-SCOPE.md), [THIRD_PARTY.json](THIRD_PARTY.json) and [SOURCES.md](SOURCES.md).
