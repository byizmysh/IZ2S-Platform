# LayeredFS in IZ2S

LayeredFS loads modified game files from the SD card. Each mod must match the
game's edition and version.

## Launch

1. Open Civilization VII → Load Game.
2. Wait for `CORE IS RUNNING`, then close Civilization VII with HOME → X.
3. To play with mods, launch the game normally, without holding R or L.
   This applies to both Switch 1 and Switch 2 titles on Nintendo Switch 2.
4. To open IZ2S in Only IZ2S or DualBoot mode, hold R while launching a
   compatible title. In DualBoot, hold L to open KaiHEN instead.

After a full console restart, activate the environment through Load Game again.
The compatible launch save does not need to be reinstalled on each restart.
LayeredFS runs on the console; the PC panel does not need to remain open.

## Mod folder

Place RomFS files under:

```text
SD:/kaihen/contents/<game ID>/romfs/
```

Use the game's 16-digit hexadecimal ID, with its last three digits set to `000`.
A Switch 1 game and its Switch 2 Edition can have different IDs. Do not guess
the prefix: find the launched game's ID in `SD:/kaihen/layeredfs/status.txt`
after launching it. Preserve the subfolder structure specified by the mod's author.

Fully close the game before copying files. Before replacing an existing mod,
back it up outside `kaihen/contents`. To disable a mod temporarily, move its
folder outside `kaihen/contents`, then relaunch the game. Do not change files
while the game is running.

## If a mod does not work

Check the game ID, game version, folder structure and completeness of the copied
files. Without mod files, the game uses its original files. Incompatible or
damaged mod files can prevent launch; remove that mod and try again. Confirm
that the mod was applied by checking its expected effect in the game itself.

## Updating to 0.5.0

Replace the SD files with the 0.5.0 package and install the launch save from the
same installer. Earlier saves do not match the HEN protocol 14 environment.
After installing the save, fully restart the console once, then select Load Game.
After `CORE IS RUNNING`, close Civ7; another restart is not needed at this point.
For DualBoot, download KaiHEN separately from its official project and copy the
contents of its `sdcard/` folder to the SD root. The verified pairing is
KaiHEN 20261201.1.

## Settings

Open LayeredFS settings and diagnostics in the panel, enable FTP in IZ2S and
read the settings. You can enable or disable mods, change the launcher override
button and configure attach. Save changes, fully restart the console and
activate the environment through Load Game again. These settings apply at HEN
startup, not immediately. Reading configuration does not confirm runtime readiness.

The configuration file is `SD:/kaihen/config/kaihen.ini`. LayeredFS is enabled
by default, the launcher override button is R, and attach is disabled. The legacy
`kaihen/layeredfs/disabled` file still disables mods; explicitly enabling them in
the panel removes that marker. Per-game attach uses the full ID of the launched
game. DualBoot menu selection is configured separately under `SD:/dualboot/`.

## Additional mod formats

The game folder supports `romfs/`, a `romfs.bin` image, or split image files
`romfs.bin/00`, `01`, … (up to 64 consecutive parts). A `romfs.replace` file
beside the image selects full RomFS replacement; without it, the image is used
as an overlay. Full replacement requires a complete, valid image. Do not create
this marker for a mod containing only changed files.

ExeFS supports `exefs/`, `exefs.nsp`, IPS patches and additional `subsdk` files.
NPDM variants must satisfy the original policy checks; integrity and compatibility
checks remain required. An incompatible mod can prevent launch. Close the game
and remove that mod's folder before retrying.

Attach is an optional component for compatible 64-bit Switch 2 games and plugins
that need process access. Ordinary RomFS mods do not require it. Its file is
`SD:/iz2s/core/bin/attach/subsdk` and it is loaded only when attach is enabled.
A game without the required libSDK interface can remain unavailable for attach
even when ordinary LayeredFS is ready.

## Remote NRO launch

Open IZ2S, connect PC Link and choose Launch on console for an installed NRO in
the panel's application library. The application must already be on the SD card.
The request uses the existing PC Link connection and requires the launcher to be
open with no application running. Acknowledging a request does not confirm that
the application launched successfully. The panel does not use the direct
`nxlink --run` protocol.
