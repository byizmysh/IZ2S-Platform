# File shortcuts in IZ2S

Pin a local video, song, picture or document to the launcher. Each card opens one file in an app you choose. For example, a PDF reader that accepts a file path at startup can open a manual directly from the launcher.

## Pin a file

1. Put the file in `SD:/media/`. Choose an installed NRO under `SD:/switch/` that supports the file format and accepts a path as its first argument.
2. Highlight the app and press **Y**. Choose **Open file with this app**.
3. Use **Left** and **Right** to select the file. Choose **Pin shortcut** to save the card. Press **B** to cancel.
4. Open the new card to launch the app with the selected file. If your app opens its own browser instead, check whether it accepts a file argument.

Press **Y** on the shortcut to remove it. Both the original file and the application stay on the card. To change the app, pin the same file again from a different app. Each path has one shortcut.

## Choose another folder

Create `SD:/iz2s/config/media-root.txt` as plain UTF-8 text without a byte order mark. Enter a single absolute folder path. For example, to browse `SD:/Books/Manuals/`, use this line.

```text
/Books/Manuals
```

The equivalent `sdmc:/Books/Manuals` also works. Leave out quotation marks, even if the name contains spaces. Delete the configuration file to restore `SD:/media/`. Reopen the picker to read the new folder. Existing shortcuts keep their original paths.

## Limits and supported files

- The picker shows up to 128 eligible files from one directory, sorted by name. It skips subfolders, hidden files, symbolic links and empty files.
- Supported extensions include video (`mkv`, `mp4`, `mov`, `webm`, `avi`, `m4v`), audio (`mp3`, `ogg`, `flac`, `wav`, `m4a`, `opus`), pictures (`jpg`, `jpeg`, `png`, `bmp`, `webp`, `gif`) and documents (`txt`, `md`, `pdf`, `epub`, `cbz`, `srt`). Your app determines which files actually open.
- IZ2S saves up to 32 shortcuts in `SD:/iz2s/config/media-pins.bin`. Keep the combined length of the two absolute `sdmc:/` paths within 510 UTF-8 bytes. The application must be at most 512 MiB.
- Game shortcuts, NX2 BreRun and menu entries cannot serve as file viewers. File shortcuts are unavailable in Split.

## When a shortcut stops opening

Check that the app and file are still present. Pin the file again after an update or replacement. Remove the old shortcut if you moved or renamed the file.

IZ2S checks the selected application in full and compares the size and modification time of each file with its saved values. It reads files up to 96 KiB in full. For larger media it samples three 32 KiB blocks at the beginning, middle and end. Changes outside these blocks can go undetected when the size and timestamp stay the same.
