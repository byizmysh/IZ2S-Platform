# IZ2S

[Installation](#installation) · [IZ2S 0.7.1](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.1) · [KaiHEN compatibility](#kaihen-compatibility) · [Requirements](#requirements) · [Controls](#applications-and-controls)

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

## KaiHEN compatibility

- **[KaiHEN 1.0.0](https://github.com/ouncebrew/kaihen/releases/tag/1.0.0) from ouncebrew** — IZ2S 0.7.1 includes the updated loader for [Linux](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.1#downloads) and M5Stack [Cardputer ADV](https://github.com/byizmysh/IZ2S-Cardputer-ADV/releases/tag/v0.7.1) (ESP32-S3FN8).
- **[KaiHEN 20261219.1](https://github.com/SeanHeuc/kaihen/releases/tag/20261219.1) from SeanHeuc’s fork** — You can stay on [IZ2S 0.7.0](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.0). No update is required.

The 0.7.1 loader validates the KaiHEN bootstrap and the `ro/main` and `core/main` NSO files structurally, so compatible KaiHEN rebuilds do not require a matching new save. The panel and launcher still display **0.7.0**. This is expected. The combined microSD package includes both menus and defaults to **DualBoot** on a fresh card.

![IZ2S 0.6.0 console launcher with the Mountains theme](docs/images/iz2s-launcher-0.6.0.jpg)

## Requirements

- Nintendo Switch 2 with firmware **23.0.1**.
- The **Nintendo Switch 1 cartridge of Civilization VII, version 1.0.0**.
- A microSD card and card reader for the matching SD package.
- For the first wireless-lobby installation: native Linux x64 / ARM64, a compatible Wi-Fi radio and your own Switch 1 `prod.keys`. Windows and WSL do not provide this initial LDN step.
- Set the console interface to **English** before starting Civilization VII.

Firmware, game edition and version are specific requirements; this release does not claim compatibility with other combinations. No Nintendo keys, BIOS, game images or personal saves are included.

## Installation

**Updating from the combined 0.7.0 package?** Back up your card and use **Update via card reader** in the panel to keep your apps and startup preference. The steps below are for a fresh installation or migration from a legacy standalone setup.

1. Back up your personal files. If you have a legacy standalone IZ2S installation, remove only its old installation files. Keep the `Nintendo` folder, personal apps and saves.
2. From the [0.7.1 release](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.1), download one Linux package (**Full** or **Lite**) and the shared `iz2sciv-core-sd.zip`. Both editions include support for x86_64 and ARM64.
3. **Extract the contents of `iz2sciv-core-sd.zip` directly into the root of your microSD card.** The resulting paths must include `SD:/iz2s/`, `SD:/kaihen/`, `SD:/switch/` and `SD:/hbmenu.nro`. Do not leave the ZIP itself on the card or put its contents inside an extra enclosing folder. Keep the existing `Nintendo` folder and personal files.
4. Extract the **Linux Full or Lite ZIP on your PC**. Open a normal desktop terminal in the extracted folder containing `install.sh` and run:

   ```sh
   sh ./install.sh
   ```

   Run it as your normal user. The installer selects x86_64 or ARM64 automatically, prepares missing system packages with administrator authorization, creates the **IZ2S 0.7.0** application shortcut and opens the panel in your existing browser. Full includes Node.js, Python and application dependencies. Lite checks installed dependencies first, reuses compatible versions and automatically downloads missing components from official sources. Verified downloads are cached and reused.

To make the microSD archive available in the panel, place a copy of the unopened ZIP beside the top-level `install.sh` before installation or beside the installed `start.sh` later.

## Applications and controls

The **`iz2sciv-core-sd.zip`** release download includes the console environment, launcher and these applications. Other applications can be installed separately.

| Application | Version | Included in SD package |
| --- | --- | --- |
| [IZ2S Cheese](https://github.com/byizmysh/iz2s-cheese) | 1.0 | Yes |
| [NX2 BreRun](https://github.com/byizmysh/nx2-brerun) | 1.3 | Yes, full-screen NRO |
| OunceShell | 20261208.1 | Yes |
| hpak | 1.0.0 | Yes |

In the launcher, **A** opens the selected application, **X** opens Add, **L3** opens Settings, and **−** opens Search. Enabling FTP on the console and connecting the panel to it are separate steps.

Open **L3 → Connection** and press **Y** to toggle USB MTP. Use **L** or **R** to switch between All, Games, Apps and Tools. Tools includes Files, Gallery, Game Saves, Storage, Network and Maintenance.

**Split remains hidden and experimental.** Full-screen compatibility does not establish Split/Float compatibility. NX2 BreRun opens full screen.

**NX2 BreRun 1.3** provides game shortcuts in the IZ2S library and is installed at `SD:/switch/nx2-brerun/nx2-brerun.nro`. See the [NX2 BreRun project](https://github.com/byizmysh/nx2-brerun) for supported games and formats.

Application companions, manifests and license files must stay with their launchers. The two menus share compatible NRO applications in `SD:/switch/`.

## Documentation and support

- See the [0.7.1 release](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.1) for package details and [0.7.0](https://github.com/byizmysh/IZ2S-Platform/releases/tag/v0.7.0) for the USB MTP, Tools and Game Saves changes.
- Open **FAQ** in the PC panel for help. Keep private keys and session tokens out of support requests.

## Authors, upstream work and licenses

**IZMYSH (@byizmysh)** develops and maintains IZ2S integration and the application adaptations. The console runtime, PC tools and SD applications retain their upstream authorship and licenses.

- **BermTheSequel, pepsipu and kurumuz**: the [ns2jb family](https://gitlab.com/BermTheSequel/ns2jb2) and console connection work.
- **Gezine, ItsNerisma / Nerisma, ave, Kinnay / Yannik Marchand**, and the contributors acknowledged by CivSwitchFS: [CivSwitch](https://github.com/Gezine/CivSwitch), [CivSwitchLDN](https://github.com/ItsNerisma/CivSwitchLDN), [CivSwitchFS](https://github.com/ItsNerisma/CivSwitchFS), its [kaiHEN port](https://github.com/s8n/CivSwitchFS-kaiHEN) and the [LDN library](https://github.com/kinnay/LDN).
- **ouncebrew and contributors**: [kaiHEN](https://github.com/ouncebrew/kaihen), LayeredFS, libkaihen and libounce. **OunceVK, Mesa/NVK/Zink, devkitPro and switchbrew contributors**: graphics and homebrew runtime components.
- **SeanHeuc and contributors** maintain the [KaiHEN fork](https://github.com/SeanHeuc/kaihen) used in earlier releases.
- **kurumuz and contributors** ported VitaShell by **TheOfficialFloW** as [OunceShell](https://github.com/kurumuz/ounceshell). OunceShell includes FTP code from [mtheall/ftpd](https://github.com/mtheall/ftpd).
- **misshexa66 and OunceCake contributors**: [filesystem tools](https://github.com/misshexa66/OunceCake).
- **PCSX-ReARMed and contributors** wrote the emulator used by IZPSX. **Olmectron** authored the nx2-relink and nx2-flow code used by NX2 BreRun. **TotalJustice** authored the [ftpsrv code used by NX2 BreRun](https://github.com/TotalJustice/ftpsrv).

The 0.7.1 SD package includes license notices for KaiHEN, hpak and OunceShell under `licenses/`, and component notices for IZ2S Cheese and NX2 BreRun under `switch/iz2s-cheese/licenses/` and `switch/nx2-brerun/licenses/`.
- **DejaVu/Bitstream, Monocypher, GitHub Octicons, Terser, Acorn and their dependencies' authors**: fonts, signature verification, icons and JavaScript processing. **Node.js, Python, Pillow, uv, OpenSSH, FFmpeg and other host-tool contributors** retain their own notices and terms.

See the [license index](LICENSES/INDEX.md) and [third-party inventory](THIRD_PARTY.json) for additional credits.

`LICENSE` and `COPYRIGHT` cover independently authored IZMYSH code under **GPL-2.0-or-later**. Components with explicit licenses, including the MIT-licensed Foldrift and IZ2S Cheese, retain their own terms.
