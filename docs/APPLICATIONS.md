# Application storage and updates

The SD kit includes IZ2S Cheese 0.8.7, IZPSX 0.5.3, Foldrift 0.3.3, and NX2 BreRUN 0.8.14. The PC library offers IZPS2 0.5.0, Book Reader 0.1.0 and BlitBun 1.15.8 separately.

Install through App library or its SD export action. A downloaded package can contain executable companions: do not rename the whole package to `launcher.iza`. Keep manifests, signatures, `.izdata` resources and licenses. The usual entry is `SD:/iz2s/modules/<id>/launcher.iza`; Foldrift uses the folder `foldrift`.

The BlitBun PC media host requires Linux. Native capture uses FFmpeg, X11/XWayland and PulseAudio/PipeWire; browser sharing requires the browser's explicit selection. Book Reader imports TXT/EPUB through its panel settings. IZ2S Cheese uses its own catalog and download interface.

In the PC library, **Download from repository** downloads the verified GitHub release asset for IZ2S Cheese, IZPSX, IZPS2, BlitBun or NX2 BreRUN. **Download .iza** or **Download .nro** exports the local copy. Use the local IZPS2 export for the IZ2S stability build. The launcher App Store over PC Link fetches a release when it matches the local package byte for byte and uses the local copy if the network download is unavailable.

Before updating, back up replaced files and preserve application settings, BIOS, games and saves. Neither BIOS nor game images are supplied.

## IZPSX BIOS and games

BIOS and game images are not included. Add your own **512 KiB (524,288-byte)** BIOS at:

```text
SD:/iz2s/modules/izpsx/bios/bios.bin
```

Put games in:

```text
SD:/iz2s/modules/izpsx/games/<game name>/
```

Keep each CUE file with all referenced BIN/IMG tracks; put PBP files in the same per-game layout.

When updating, preserve settings and these folders:

```text
bios/
games/
saves/
```

IZPSX 0.5.3 uses these paths.

## IZPS2 BIOS and games

BIOS and game images are not included. Put your own **4 MiB** PS2 BIOS dump in `SD:/iz2s/modules/izps2/bios/` and ISO/CHD game images in `SD:/iz2s/modules/izps2/games/`. Create these folders if needed. Preserve BIOS, games, saves and settings when updating.

## NX2 BreRUN

The SD archive installs NX2 BreRUN at `SD:/iz2s/modules/nx2-brerun/launcher.nro`. The launcher also recognizes `nx2-brerun.nro` in that folder from the standalone release. Keep existing data folders when updating. Select NX2 BreRUN in the launcher to open it full screen. [NX2 BreRUN source and documentation](https://github.com/byizmysh/nx2-brerun)
