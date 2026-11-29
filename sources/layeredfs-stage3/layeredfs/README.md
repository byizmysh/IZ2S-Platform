# LayeredFS

kaiHEN loads game mods from the SD card, in a layout like Atmosphère's.
HEN sets this up each time it starts; no plugin is needed. kaiHEN reads
only the `kaihen/` folders below, never `atmosphere/`.

## Where a game's mods go

Each game's mods go in `sdmc:/kaihen/contents/<folder-id>/`. The folder ID
is the program ID the game runs with on Switch 2, with its last three
digits set to `000`:

- A Switch 2 game, or a Switch 1 game with its Switch 2 Edition, runs with
  an ID that starts with `04`. Tears of the Kingdom with its Switch 2
  Edition uses `0400f2c0115b6000`, while its Switch 1 title ID, which
  Atmosphère's folder uses, is `0100f2c0115b6000`.
- A Switch 1 game without a Switch 2 Edition runs with its Switch 1 title
  ID, which starts with `01`: the same folder name as Atmosphère's.

To find a game's folder, launch the game once and read
`sdmc:/kaihen/layeredfs/status.txt`. Its last line names the folder that
the game's mods were read from.

## What a mod can replace

In a game's folder:

| Path | Effect |
| --- | --- |
| `romfs/` | Each file replaces the game's RomFS file at the same path, or adds a new file. The game's installed update is applied first. A mod cannot remove a file. |
| `romfs.bin` | A RomFS image. Its files replace or add to the game's, and files in `romfs/` take precedence over it. |
| `exefs/` | Each file replaces the game's code file of that name (`main`, `rtld`, `sdk`, `subsdk0` and so on). A file named `<name>.stub` removes the game's `<name>`. |
| `exefs.nsp` | An ExeFS package (PFS0) that replaces all of the game's code files. The files and stubs in `exefs/` apply over it. |

The game's own `main.npdm` is always used. The system checks its
signature, so a `main.npdm` in a mod is ignored and cannot be removed.

Patches named by build ID work as in Atmosphère:

| Path | Effect |
| --- | --- |
| `sdmc:/kaihen/exefs_patches/<name>/<build-id>.ips` | Patches every game code file (NSO) with that build ID. A replacement in `exefs/` takes precedence. A code file stored with ZBIC compression is not patched. |
| `sdmc:/kaihen/nro_patches/<name>/<build-id>.ips` | Patches every NRO with that build ID when it is loaded. |

A patch's file name is the build ID in hex, followed by `.ips` or `.ips32`
(the IPS32 format). Trailing zero bytes of the ID can be left out. `<name>`
is any folder name, so each patch set can have its own folder.

## When changes apply

Mods are read when a game launches. Close the game, change its mods, and
launch it again; HEN does not need to restart. NRO patches are read each
time an NRO loads.

## Turning mods off and checking them

- To turn mods off, create the empty file
  `sdmc:/kaihen/layeredfs/disabled`. LayeredFS stays off from HEN's next
  start until you delete it.
- `sdmc:/kaihen/layeredfs/status.txt` says whether LayeredFS is on, why
  not if it is off, and where the last game's mods were read from.

## Limits

- A mod can have any number of files. HEN keeps each running game's list
  of replaced files in 6 MiB that it reserves in FS's memory; a mod of more
  than 10,000 files fits. A game whose list does not fit runs without its
  RomFS mods.
- If preparing a game's RomFS mods takes more than 10 seconds, that launch
  runs without them. The next launch tries again.
- LayeredFS works with the FS builds that kaiHEN has been prepared for:
  Switch 2's FS with or without the exFAT driver. On any other build,
  `status.txt` says that installing LayeredFS failed, and games run without
  mods.

## How it works

HEN installs LayeredFS into the FS process itself. FS then serves the SD
files in place of a game's RomFS and ExeFS files, and applies ExeFS IPS
patches, without a plugin process. This folder holds the code that runs in
FS (the resident) and the code HEN uses to build and install it. HEN's own
orchestration is in `../hen/source/layeredfs_*`.

The folder ID is `contentsFolderId` in `storage_bindings.cpp`. Besides
`disabled` and `status.txt`, `/kaihen/layeredfs/` holds `cache/`, each live
view's metadata, which HEN empties at boot. Homebrew can read LayeredFS's
state with `henGetLayeredFsStatus`.

## Installation

HEN qualifies FS before it writes anything (`fs_image`). FS's text must be
one of the builds with a plan (`fs_plan`, generated into `plans/`): FS with
the exFAT driver (text size `0x24e000`) or without it (`0x23e000`). The text size
selects the plan, then its fingerprints and every word its hooks displace
must match. It then:

1. stages a temporary resident in the empty end of FS's text (the last
   `0xb00` bytes; `tail_image`, `stage_tail`) and branches the RomFS Read
   and GetSize entries to it (`install_hooks`);
2. uses that resident to grow FS's heap, stages the built-in image
   there, maps it executable and runs its self-test
   (`layeredfsMappedSelfTest`);
3. moves the entries to the mapped image and installs the RomFS open and
   release hooks and the CodeFS hooks (`codefs_hooks`).

HEN prepares a title's view while PM holds its launch, stages it in FS heap
as an immutable context and asks an FS worker to publish it through the
mailbox in `ResidentRoot`. Storages opened afterwards are bound to that view
(`storage_bindings`, `romfs_mount_bindings`, `codefs_bindings`) and keep it
until their final release.

## RomFS views

For each launch whose folder has RomFS files, loose in `romfs/` or in
`romfs.bin`, HEN:

1. opens the game's RomFS as FS gives it to the game, update applied: FS
   command 205 (OpenDataStorageWithProgramIndex, index 0), or command 200,
   on a clone of HEN's FS root that briefly carries the game's process
   identity (`../hen/source/layeredfs_program_context.cpp`);
2. lays all files over the RomFS in one pass (`romfs_compose`); a loose
   file shadows the same path in `romfs.bin` (`romfs_list` reads the
   image's file list). Existing
   files are replaced in place or moved when their size changes, new files
   and their directories go into copies of the tables at the end of the
   storage, which read the original tables from the base;
3. writes the new metadata (header, entries, link patches) to the view's
   cache file;
4. names every file-backed range by its SD path: a loose file, `romfs.bin`
   at the file's offset, or the cache.

The resident reads such a range by opening the file through FS's original
OpenFile on the SD filesystem that HEN qualified at installation, reading,
and releasing it (`romfs_path_source.cpp`), the calls that ExeFS overrides
also make inside FS. A view therefore holds no file open, and HEN no file
session.

There is no file count limit. An unread file costs only its range records
and its name relative to the title's romfs folder in the view region that HEN
reserved in FS's heap; the view stores the folder and the cache path once.
HEN grows FS's heap by `FsHeapExpansion` (6 MiB, `fs_image.hpp`), of which
the views get all but the first 0x2e000 bytes or so. A view that does not fit
is not published, and the game starts without it. HEN's own 8 MiB heap holds
the catalog, ranges and view bytes while it prepares a view.

## ExeFS views

The resident builds a game's ExeFS view itself, when Loader mounts the
game's code (`codefs_runtime.cpp`, `codefs_mount.cpp`). It reads the game's
`exefs/` folder, its `exefs.nsp` and the IPS patches in
`/kaihen/exefs_patches/`, and lists the native files. For each name, the
view takes, in order of precedence, a loose file, a stub that hides the
name, a member of `exefs.nsp`, and the native file (`codefs_view.cpp`).
`main.npdm` always comes from the game, because Loader checks its
signature.

The view is bound to that CodeFS object (`codefs_bindings`) until its final
release. A package member is a window into `exefs.nsp`
(`codefs_package_runtime.cpp`). An NSO with a matching IPS patch becomes a
virtual uncompressed NSO, decompressed and patched as it is read
(`codefs_ips_runtime.cpp`). HEN is not involved, so a change on SD applies
at the next mount.

## Constraints

- Code that runs in FS must not make IPC calls: an FS worker that calls back
  into FS can deadlock. Sources read staged FS heap bytes or call an
  FS-owned file object's Read method directly (`romfs_path_source.cpp`,
  `fs_sd_capture`).
- The resident calls FS's original entries through the plan's callable
  thunks (`callable_original_size` and `callable_original_read`), which HEN
  stages in the end of FS's text. The GetSize entry inherits
  the SDK's `PACIBSP` and must not sign its return address again
  (`resident_entry.S`).
- Staged code, gateways and mappings stay in FS until the FS process exits,
  because an FS worker may still be running in them. Restoring the entry
  branches does not prove quiescence.
- The built-in image must fit its eight code pages (32768 bytes,
  `BUILTIN_CODE_SIZE`); the build
  checks this.

## Resident images

Both images describe themselves (`resident_image.hpp`). Each begins with a
table (`resident_header.S`) of linker-computed offsets from the image's
start: its entry points, the 8-byte slots HEN fills before installing it,
and its relocation records. HEN reads the table from the image it embeds,
applies the relocations for the address the image runs at, and fills the
slots. No layout header is generated, and the offsets cannot disagree with
the image.

Both images are linked as position-independent executables at zero
(`resident.ld`). The built-in image runs at a page-aligned address in FS's
heap. The tail image uses the tiny code model and literal loads, never
`ADRP`, so it runs at any 4-byte aligned address in an FS text tail.

The resident holds no FS address. The FS functions it calls, the
continuations of the functions it hooks and its data come from slots, which
HEN fills from the plan of the qualified FS build (`FsPlan` in
`fs_plan.hpp`). Supporting another FS build means a new plan in `plans/`,
not a new resident.

## Building and testing

HEN's Makefile runs `make builtin-image`, which links the temporary
resident (`build/builtin-tail.bin`) and the mapped image
(`build/builtin-resident.bin`). It needs devkitA64 and libounce-nx's
`switch2_cpu.mk`; pass `LIBOUNCE_NX=DIR` for an installed libounce.

`make test` builds and runs the host tests. Run them from this folder:
`tail-image-test` reads the built images from `build/`.
