# Install and update IZ2S for Civilization VII

[Requirements and PC installation](../README.md#requirements)

This guide follows the panel's four installation steps. Use panel and menu 0.5.0 from the same `IZ2S-0.5.0` package. Initial LDN delivery requires native Linux, a compatible Wi-Fi radio and your own Switch 1 keys. The target is Switch 2 firmware **23.0.1** and the **Nintendo Switch 1 cartridge of Civilization VII 1.0.0**.

## 1. SD card

Extract `IZ2S-0.5.0-linux.zip` on your PC. Inside the extracted `IZ2S-0.5.0-linux` folder, run `sh ./install.sh --launch` to install and open the panel. The same folder contains `iz2sciv-core-sd.zip` next to `install.sh`.

Back up any files you will replace. Extract the contents of **`iz2sciv-core-sd.zip`** into the card root so the `iz2s` folder sits directly at `SD:/iz2s/`. If you need a fresh copy of the SD ZIP, use **Download SD archive** in step 1 of the panel.

If an older IZ2S is installed, update the SD files as part of this procedure. Merge folders and replace matching package files. Preserve `Nintendo`, other applications, BIOS, games, saves and settings. Keep the included licenses. Safely eject the card, then insert it into the powered-off console.

The package contains the matching native runtime, launcher resources, IZ2S Cheese, IZPSX, Foldrift and NX2 BreRUN. It deliberately does not distribute a console-specific GPU cache. Use the SD files from one installer package. IZ2S-only is the default in `SD:/dualboot/defaults/`; a mode explicitly chosen in the panel is included in its configured SD download as `SD:/dualboot/boot-mode.txt`. The panel links to the [latest official Kaihen release](https://github.com/ouncebrew/kaihen/releases/latest). Kaihen is not in the IZ2S SD archive. A newer Kaihen may be installed without implying DualBoot compatibility.

## 2. Prepare PC

Open the panel's PC preparation step. Supply your own `prod.keys` from your own Switch 1 through the panel; keys are not provided. Complete the dependency and permissions checks shown there. The panel provides the permission command when Linux networking requires it.

Choose the Wi-Fi radio used for LDN delivery. Ethernet alone cannot perform this step. The selected radio is temporarily released for delivery and restored afterwards. Keep the console on a network that the PC can reach after restoration. Do not use WSL for the initial LDN operation.

## 3. Connect and install save

1. Fully reboot the console.
2. Select **English** for the interface and **English (US)** for USB keyboard input, before launching Civilization VII:
   - Interface: `HOME → System Settings → System → Language → English`.
   - Input: `HOME → System Settings → Controllers & Accessories → USB Keyboard → English (US)`.
3. **If you are repeating the full procedure or switching from another loader:** clear all Civilization VII save data for the selected profile. Open `HOME → System Settings → Data Management → Delete Save Data → Civilization VII → Your profile`. This also deletes personal Civilization VII saves for that profile.
4. Create a fresh lobby: `Civilization VII 1.0.0 → Multiplayer → Wireless → Create Game → Host Lobby`.
5. Confirm **I rebooted the console and opened a new wireless lobby**, then press **Connect and install save**.

The panel delivers the initial loader, restores the PC's Wi-Fi, checks the loader and automatically installs `IZ2SCIV.Civ7Save`. Leave **Awaiting payload** open until completion. A second manual install action is not required on success. Automatic save installation does not remove other game saves; the manual Civilization VII save clearance in step 3 does remove saves for the selected profile.

**Session status** shows progress and recovery actions. If automatic discovery fails, open **Console IP: automatic search or address selection**, directly below that status card. Find addresses, select and verify one, or enter the address shown on the console. Network candidates are not proof of a compatible loader; the panel validates it before sending. Return to automatic detection when needed.

If save installation fails after connection succeeds, use the offered retry action. If the network restoration fails, use **Restore PC Wi-Fi** before another transfer. After an interrupted LDN delivery, open a new lobby and confirm it before retrying. Session logs are available for diagnosis.

## 4. Launch IZ2S

After installing or replacing the launch save, **fully restart the console once**, then open Civilization VII and choose **Load Game**. On later boots, reuse the installed compatible save.

Wait for **IZ2S CORE IS RUNNING**. A black screen alone does not confirm success; allow about a minute before trying the next step. If IZ2S does not open, fully restart before another Load Game attempt. Close Civilization VII with **HOME → X** so HEN can prepare LayeredFS. Do not reboot after this point. Hold **R** and press **A** on a game to open IZ2S. In DualBoot, hold **L** and press **A** for the Kaihen menu. In KaiHEN-only mode, **R + A** opens KaiHEN and **R + L + A** opens IZ2S for recovery. If the launcher does not open on the first attempt, repeat the held-button launch once.

If the console reports FAILED, filesystem access is unavailable, or the attempt freezes, fully reboot and retry the launch procedure. If it fails more than seven times, repeat the full installation procedure. A persistent `sd-verify` failure requires matching SD files and a newly installed matching trigger save; do not disable integrity checks.

For later launches, use the panel's **Launch** view. It shows the launch instructions first and offers a route to repeat the complete setup when necessary. Optional PC Link and FTP tools are below the launch instructions.

## PC Link and FTP

For PC Link, open **Launch → Configure PC Link**, enter the console’s local IPv4 address and click **Start PC Link**. Download `pc-link.cfg` and save it at `SD:/iz2s/pc-link.cfg`. Reopen IZ2S, then press **R + L3**. The PC and console must be on the same local network. If another IZ2S panel is using PC Link, pause it first.

For FTP, click **Connect FTP** in the panel after enabling the console's FTP server. Open **Super File Bros** for files or **App library** for applications. The normal console FTP port is 1425; use the actual address and port displayed on the console. After removing the console from its dock, connect it to Wi-Fi that can reach the PC.

## Updating an existing installation

Install the new PC archive into a new folder. Back up replaced SD files on the PC, copy only the prepared SD package and verify the copy before safe removal. Use a card reader or an independent FTP app if IZ2S has a runtime resource open; its own FTP server cannot replace a locked ROMFS safely.

When migrating from IZ2S without LayeredFS, install the complete SD package and its launch save through the panel. Compatible menu and application updates only require replacing the SD files. If an update changes the system environment, use the matching save from the same installer. See [compatibility](../COMPATIBILITY.md).

Keep the console's working shader cache. Cache replacement is fixed in this revision, and validation remains tied to the shader and driver. A first launch that legitimately needs a new cache can still take longer than a warm launch.

## LayeredFS

After **Civ7 → Load Game → CORE IS RUNNING**, close Civilization VII with **HOME → X**. Hold **R** while launching a Switch 1 or Switch 2 game to open IZ2S. Launch ordinary Switch 1 and Switch 2 games **without R or L** to use their mods.

LayeredFS runs on the console. After installation, no PC server or continuously open panel is required. DualBoot is compatible with the pinned Kaihen 20261201.1 menu and HEN protocol 14; another Kaihen release needs a new compatibility check. Following a full console restart, activate the environment through Civ7 → Load Game again; reinstalling the launch save is not required for each restart.

Use mod files made for your game's edition and version. Close the game before adding, replacing or removing its mods.
