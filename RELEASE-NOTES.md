# IZ2S 0.5.0

IZ2S 0.5.0 adds **DualBoot with KaiHEN**, opens IZ2S through compatible **Switch 1 and Switch 2 titles on Nintendo Switch 2**, and brings a simpler PC panel and console Options menu. The application collection includes **NX2 BreRun 0.9.0**.

## DualBoot and launch modes

The panel offers three choices. **Only IZ2S** is the default for a new installation.

| Mode | R + A | L + A |
| --- | --- | --- |
| Only IZ2S | IZ2S | Ordinary game launch |
| DualBoot | IZ2S | KaiHEN |
| Only KaiHEN | KaiHEN | Ordinary game launch |

These shortcuts apply when the compatible console environment is active. Hold the indicated shoulder button while opening the title. In Only KaiHEN mode, **R + L + A** opens the reserve IZ2S menu.

Mode information lives under `SD:/dualboot/`. IZ2S and KaiHEN keep separate application locations. KaiHEN is downloaded separately from its official project. The panel shows the detected version and provides the download option when the selected mode needs it.

The verified shared-environment pairing is **KaiHEN 20261201.1 with HEN protocol 14**.

When a required KaiHEN entry file is missing, DualBoot can fall back to IZ2S. The panel distinguishes a selected mode, a mode saved to the console, and the result of its last file check. An offline preview does not report that it changed the console.

## Launching through Switch 1 titles

IZ2S can now open through compatible Switch 1 titles as well as Switch 2 titles. Both run **on a Nintendo Switch 2 console**.

In DualBoot, **R + A → IZ2S** and **L + A → KaiHEN** apply to both title families. Close the current title with **HOME → X** before opening another session. Start games normally, without either shoulder-button shortcut, for ordinary play and matching mods.

## Clearer PC panel

- **Instructions follow the selected mode.** The SD-card page changes its description and download choices for Only IZ2S, DualBoot and Only KaiHEN. Only IZ2S does not prompt you to download KaiHEN.
- **Choose the mode before preparing the card.** A first-time choice does not require an already running IZ2S FTP server. Changing the mode on a configured console remains a separate connected action.
- **Installation and everyday use are easier to distinguish.** Setup steps remain together; file access and the application library appear in their own context.
- **Connection states are explicit.** FTP enabled on the console, FTP connected to this panel, PC Link connected, and local server unavailable are separate states.
- **A more compact layout.** The main container is centered with a maximum width of 1600 px and adapts to narrower windows. Button combinations use consistent key symbols, paths use code formatting, and important status messages have distinct visual treatments.
- **Useful preview.** You can switch modes and inspect their instructions without applying console changes. Technical details and the session log stay available separately from the main instructions.

## Faster startup and improved stability

**Load Game preparation and console menu startup have been significantly accelerated.** The changes address separate parts of the launch process.

- **Load Game preparation.** Repeated processing of already available data has been reduced, making the computational stage substantially lighter. Compatibility checks and the established operation order remain in place.
- **Menu graphics.** The large graphics program has been split into smaller rendering layers. Hidden interface elements can be skipped, and each visible layer draws within its own area. This reduces the amount of work required to prepare and draw the menu.
- **Graphics cache reuse.** Compatible cached graphics state is reused after its identity and integrity have been checked. An early startup screen provides feedback while remaining preparation finishes. The startup screen and the fully usable menu are separate milestones.
- **Less file-system overhead.** Catalog metadata reads avoid unused timestamp queries and redundant file operations. Artwork and incoming-application processing stay deferred, so they do not all block the first menu frame.
- **Steadier animation.** Background timing is independent of the frame counter, and card effects finish instead of running indefinitely. Idle rendering keeps a regular cadence without adding a continuous SD scan or extra background workers.

These improvements target the work performed during startup. The benefit varies with the console, the installed applications and the cache state.

Stability changes address specific problems: the diagonal seam during an application's opening animation, inconsistent card animation in idle, partial graphics-resource cleanup, and a missing KaiHEN entry preventing the intended menu from opening. The panel also separates preview, pending changes and saved console state, reducing misleading status messages and unavailable actions during initial setup.

## Console menu and animation

**L3** opens **Options**, with three consistently styled rows for **FTP**, **PC Link** and **Split**. Active services have a light green highlight and a visible status. The header has more space above the first row.

| Control | Action |
| --- | --- |
| L3 | Open or close Options |
| L + R3 | Toggle FTP |
| R + L3 | Toggle PC Link |
| R + Up | Begin selecting compatible IZA applications for Split |

L3 and R3 mean pressing the left and right sticks. NRO applications continue to open full screen.

The selected card now performs a short pulse and settles after approximately two seconds. Selecting another card starts its own pulse. The decorative wave has its own timing, so card animation no longer needs to loop indefinitely to keep the background moving.

The native renderer and its menu assets form a matching set; they should be kept together when updating.

## NX2 BreRun 0.9.0

[**NX2 BreRun 0.9.0**](https://github.com/byizmysh/nx2-brerun) is a launcher for compatible Switch 1 and Switch 2 game dumps on Nintendo Switch 2. Switch 1 launches require an active compatible LayeredFS environment.

The release NRO and its `standin.nso` companion are included together; the launcher is at `SD:/iz2s/modules/nx2-brerun/launcher.nro`. Keep existing game data beside the application when updating; no game dumps, keys or saves are supplied.

## Installation

Download [**IZ2S-0.5.0-linux.zip**](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.5.0/IZ2S-0.5.0-linux.zip), extract it on Linux and open the extracted folder. Run:

```sh
sh ./install.sh --launch
```

The installer prepares the PC panel and creates its application-menu shortcut. The package also includes **iz2sciv-core-sd.zip**, an archive of IZ2S installation files. Extract its contents to the root of your SD card. Select IZ2S-only, DualBoot or KaiHEN-only in the panel and follow its SD, PC preparation, connection/save and launch steps. For DualBoot or KaiHEN-only, download KaiHEN separately and copy the contents of its `sdcard/` folder to the SD root.

See `README.md` inside the downloaded archive for requirements and the complete procedure. [SHA256SUMS.txt](https://github.com/byizmysh/IZ2S-Platform/releases/download/v0.5.0/SHA256SUMS.txt) contains the download checksums.
