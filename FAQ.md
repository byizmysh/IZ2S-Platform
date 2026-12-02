# Frequently asked questions

[English](FAQ.md) · [Русский](FAQ.ru.md) · [简体中文](FAQ.zh.md) · [Español](FAQ.es.md)

[Русский](FAQ.ru.md) · [Full installation guide](docs/INSTALLATION.md)

## 1. What is needed for the first installation?

A Nintendo Switch 2 on firmware **23.0.1**, the **Nintendo Switch 1 cartridge of Civilization VII 1.0.0**, a microSD card, native Linux with a compatible Wi-Fi adapter, and your own Switch 1 `prod.keys`. Select English for the console interface and English (US) for USB keyboard input before opening the game.

## 2. Which console languages should I select?

Choose English for the interface and English (US) for USB keyboard input before launching the game. The paths are `HOME → System Settings → System → Language → English` and `HOME → System Settings → Controllers & Accessories → USB Keyboard → English (US)`. This edition includes the PC panel only for native Linux; Windows and WSL are not supported release hosts.

## 3. Where should I extract the SD archive?

Extract `IZ2S-0.5.0-linux.zip` on your PC and find `iz2sciv-core-sd.zip` next to `install.sh`. Extract the SD archive to the card root so the paths begin with `SD:/iz2s/`. You can download another copy from the panel. Merge folders and replace matching package files when updating. Keep `Nintendo`, other apps, BIOS, games, saves and settings. Preserve the included license files and safely eject the card. KaiHEN is downloaded separately; DualBoot compatibility has been verified with KaiHEN 20261201.1.

## 4. When should I repeat the full procedure?

Reuse a compatible save after updating. Repeat the full procedure when the save needs replacing, when switching from another loader, or after more than seven unsuccessful launches. In step 3, clear all Civilization VII save data for the selected profile in `HOME → System Settings → Data Management → Delete Save Data → Civilization VII → Your profile`.

## 5. Do I install the save manually after reconnecting?

No. **Connect and install save** restores PC Wi-Fi, verifies the loader and automatically writes `IZ2SCIV.Civ7Save`. Leave Awaiting payload open until the operation finishes. If installation fails, the panel offers a retry; it does not treat an unconfirmed write as success.

## 6. Will the automatic installer remove my other game saves?

Automatic installation replaces only `IZ2SCIV.Civ7Save`. A full repeat or a switch from another loader requires you to manually clear all Civilization VII save data for the selected profile in System Settings at step 3. That manual action also removes your personal Civilization VII saves for that profile.

## 7. The console IP was not found. What should I do?

Expand the IP settings directly under **Session status**. Search and check a proposed address or enter the IP displayed by the console. Keep Awaiting payload open and ensure PC Wi-Fi has been restored. FTP availability alone does not prove that the game loader is ready.

## 8. How do I launch after installation?

After installing or replacing the launch save, fully restart once, then open Civilization VII and choose Load Game. Follow the panel until IZ2S CORE IS RUNNING, then close Civilization VII with HOME → X without restarting the console. In DualBoot, hold R and press A on a Switch 1 or Switch 2 game to open IZ2S; hold L and press A for KaiHEN. In KaiHEN-only mode, R + A opens KaiHEN and R + L + A opens recovery IZ2S. Repeat the button-held launch once if required. Full failure/retry instructions are in the [guide](docs/INSTALLATION.md#4-launch-iz2s).

## 9. How do I configure PC Link or FTP?

For PC Link, open **Launch → Configure PC Link**, enter the console’s local IPv4 address and click **Start PC Link**. Download `pc-link.cfg` and save it at `SD:/iz2s/pc-link.cfg`. Reopen IZ2S, then press **R + L3**. The PC and console must be on the same local network. If another IZ2S panel is using PC Link, pause it first.

After IZ2S starts on the console, press **L + R3**, then **Connect FTP** in the panel. FTP inside IZ2S is not available for the first SD copy.

## 10. Why does the launcher sometimes start slowly or show sd-verify?

A new shader/driver cache can require compilation. This revision fixes a cache-replacement failure that previously repeated compilation at every launch. Preserve the local cache; do not distribute another console's cache. An sd-verify error means the expected runtime and installed files must be compared by size and SHA-256, including the launch save's manifest. Use one matching package and reinstall its save when required.

## LayeredFS

After **Civ7 → Load Game → CORE IS RUNNING**, close Civilization VII with **HOME → X**. In DualBoot, use **R + A** on a Switch 1 or Switch 2 game to open IZ2S, or **L + A** for KaiHEN. Launch ordinary Switch 1 and Switch 2 games **without R or L** to use their mods.

LayeredFS runs on the console. After installation, no PC server or continuously open panel is required. Following a full console restart, activate the environment through Civ7 → Load Game again; reinstalling the launch save is not required for each restart.

Use mod files made for your game's edition and version. Close the game before adding, replacing or removing its mods.
